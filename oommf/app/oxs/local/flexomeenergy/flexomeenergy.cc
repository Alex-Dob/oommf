#include <string>
#include <cstdio>
#include "flexomeenergy.h"
#include "flexomeenergy-cell.h"
#include "oxsprofile.h"
#include "director.h"
#include "key.h"
#include "mesh.h"
#include "meshvalue.h"
#include "simstate.h"
#include "threevector.h"
#include "rectangularmesh.h"
#include "oxsexcept.h"
#include "energy.h"
#include "nb.h"

OXS_EXT_REGISTER(FlexoMEEnergy);

FlexoMEEnergy::FlexoMEEnergy(
  const char* name,
  Oxs_Director* newdtr,
  const char* argstr)
  : Oxs_ChunkEnergy(name, newdtr, argstr),
    b1(0.), b2(0.), mesh_id(0)
{
  b1 = GetRealInitValue("b1");
  b2 = GetRealInitValue("b2");

  // Получаем указатель на электрическое поле
  OXS_GET_INIT_EXT_OBJECT("E_field", Oxs_VectorField, E_field);

  if (!E_field.GetPtr()) {
    throw Oxs_ExtError(this, "E_field object not found or invalid.");
  }

  const std::string backend = GetStringInitValue("backend","cpu");
  if(backend != "cpu" && backend != "cuda") {
    throw Oxs_ExtError(this,"FlexoMEEnergy backend must be cpu or cuda.");
  }
  use_cuda = backend == "cuda";
  profile = GetIntInitValue("profile",0) != 0;
  share_spins = GetIntInitValue("cuda_share_spins",0) != 0;
  VerifyAllInitArgsUsed();

  // Настройка выходных данных
  Px_output.Setup(this, InstanceName(), "Px", "C*m",
                  &FlexoMEEnergy::UpdateDerivedOutputs);
  Py_output.Setup(this, InstanceName(), "Py", "C*m",
                  &FlexoMEEnergy::UpdateDerivedOutputs);
  Pz_output.Setup(this, InstanceName(), "Pz", "C*m",
                  &FlexoMEEnergy::UpdateDerivedOutputs);
  P_total_output.Setup(this, InstanceName(), "P_total", "C*m",
                        &FlexoMEEnergy::UpdateDerivedOutputs);
  P_vector_output.Setup(this, InstanceName(), "P_vector", "C/m^2",
                         &FlexoMEEnergy::FillPolarizationVectorOutput);
  P_integral_output.Setup(this, InstanceName(), "P_integral", "C*m",
                           &FlexoMEEnergy::FillIntegralPolarizationOutput);

  Px_output.Register(director, 5);
  Py_output.Register(director, 5);
  Pz_output.Register(director, 5);
  P_total_output.Register(director, 5);
  P_vector_output.Register(director, 5);
  P_integral_output.Register(director, 5);
}

FlexoMEEnergy::~FlexoMEEnergy()
{
  if(use_cuda && share_spins) {
    fprintf(stderr,"OXS_FLEXO_SHARED_SPINS %llu %llu\n",
            reused_spin_uploads,shared_spin_calls);
    if(summed_output_calls) {
      fprintf(stderr,"OXS_FLEXO_SUM_OUTPUTS %llu\n",summed_output_calls);
    }
  }
  if(profile && cuda_calls) {
    fprintf(stderr,"OXS_FLEXO_CUDA %llu %.17g\n",cuda_calls,cuda_seconds);
  }
}

OC_BOOL FlexoMEEnergy::Init()
{
  mesh_id = 0;
  polarization_state = 0;
  cuda_plan.reset();
  polarization.Release();
  polarization_x.Release();
  polarization_y.Release();
  polarization_z.Release();

  return Oxs_ChunkEnergy::Init();
}

void FlexoMEEnergy::ComputeEnergyChunkInitialize(
  const Oxs_SimState& state,
  Oxs_ComputeEnergyDataThreaded& ocedt,
  Oc_AlignedVector<Oxs_ComputeEnergyDataThreadedAux>& thread_ocedtaux,
  int number_of_threads) const
{
  // Выделяем память под поляризацию при смене сетки
  if (mesh_id != state.mesh->Id()) {
    // Кэшируем электрическое поле на всей сетке
    E_cached.AdjustSize(state.mesh);
    OC_INDEX size = state.mesh->Size();
    for (OC_INDEX i = 0; i < size; ++i) {
      ThreeVector pt;
      state.mesh->Center(i, pt);
      E_field->Value(pt, E_cached[i]);
    }
    polarization.AdjustSize(state.mesh);
    polarization_x.AdjustSize(state.mesh);
    polarization_y.AdjustSize(state.mesh);
    polarization_z.AdjustSize(state.mesh);
    mesh_id = state.mesh->Id();
    cuda_plan.reset();
  }
  if(use_cuda && state.mesh->Size() > 0) {
    Oxs_ScopedProfile timer(profile ? &cuda_seconds : nullptr);
    PrepareCuda(state,ocedt);
    if(profile) ++cuda_calls;
  }
}

void FlexoMEEnergy::ComputeEnergyChunkFinalize(
  const Oxs_SimState& state,
  Oxs_ComputeEnergyDataThreaded& ocedt,
  Oc_AlignedVector<Oxs_ComputeEnergyDataThreadedAux>& thread_ocedtaux,
  int number_of_threads) const
{
  if(use_cuda && state.mesh->Size() > 0) FinalizeCuda(state,thread_ocedtaux[0]);
}

void FlexoMEEnergy::ComputeEnergyChunk(
  const Oxs_SimState& state,
  Oxs_ComputeEnergyDataThreaded& ocedt,
  Oxs_ComputeEnergyDataThreadedAux& ocedtaux,
  OC_INDEX node_start,
  OC_INDEX node_stop,
  int threadnumber) const
{
  const Oxs_MeshValue<ThreeVector>& spin = state.spin;
  const Oxs_MeshValue<OC_REAL8m>& Ms = *(state.Ms);
  const Oxs_MeshValue<OC_REAL8m>& Ms_inverse = *(state.Ms_inverse);

  const Oxs_CommonRectangularMesh* mesh
    = dynamic_cast<const Oxs_CommonRectangularMesh*>(state.mesh);
  if (!mesh) {
    throw Oxs_ExtError(this, "Only RectangularMesh is supported.");
  }

  OC_INDEX size = mesh->Size();
  if (size < 1) return;
  if(use_cuda) {
    CopyCudaRange(ocedt,node_start,node_stop);
    return;
  }

  OC_INDEX xdim = mesh->DimX();
  OC_INDEX ydim = mesh->DimY();
  OC_INDEX zdim = mesh->DimZ();
  OC_INDEX xydim = xdim * ydim;

  // Шаги сетки
  OC_REAL8m dx = mesh->EdgeLengthX();
  OC_REAL8m dy = mesh->EdgeLengthY();
  OC_REAL8m dz = mesh->EdgeLengthZ();

  // Коэффициенты для конечных разностей
  OC_REAL8m idx  = 1.0 / (2.0 * dx);   // центральная
  OC_REAL8m idy  = 1.0 / (2.0 * dy);
  OC_REAL8m idz  = 1.0 / (2.0 * dz);
  OC_REAL8m idx1 = 1.0 / dx;           // односторонняя
  OC_REAL8m idy1 = 1.0 / dy;
  OC_REAL8m idz1 = 1.0 / dz;

  const OC_REAL8m hcoef = -1.0 / MU0;
  OC_REAL8m cell_volume = mesh->Volume(0);

  Nb_Xpfloat energy_sum = 0.0;

  OC_INDEX x, y, z;
  mesh->GetCoords(node_start, x, y, z);

  OC_INDEX i = node_start;
  while (i < node_stop) {
    OC_INDEX xstop = xdim;
    if (xdim - x > node_stop - i) xstop = x + (node_stop - i);

    while (x < xstop) {
      OC_REAL8m Ms_i = Ms[i];

      if (Ms_i == 0.0) {
        if (ocedt.energy) (*ocedt.energy)[i] = 0.0;
        if (ocedt.H) (*ocedt.H)[i].Set(0., 0., 0.);
        if (ocedt.mxH) (*ocedt.mxH)[i].Set(0., 0., 0.);
        polarization[i].Set(0., 0., 0.);
        polarization_x[i] = 0.0;
        polarization_y[i] = 0.0;
        polarization_z[i] = 0.0;
        ++i; ++x;
        continue;
      }

      OC_REAL8m Msii = Ms_inverse[i];
      const OC_REAL8m hmult = hcoef * Msii;

      ThreeVector m = spin[i];

      // Получаем электрическое поле в этой точке
      ThreeVector E = E_cached[i];

// ===== ВЫЧИСЛЕНИЕ ГРАДИЕНТОВ ЭЛЕКТРИЧЕСКОГО ПОЛЯ =====
ThreeVector dE_dx(0.,0.,0.), dE_dy(0.,0.,0.), dE_dz(0.,0.,0.);

// dE/dx
if (xdim == 1 || (((x == xdim - 1) || (Ms[i+1] == 0)) && ((x == 0) || (Ms[i-1] == 0)))) {
  dE_dx.Set(0.,0.,0.);
} else if (x == 0 || Ms[i-1] == 0) {
  dE_dx = (E_cached[i+1] - E) * idx1;
} else if (x == xdim-1 || Ms[i+1] == 0) {
  dE_dx = (E - E_cached[i-1]) * idx1;
} else {
  dE_dx = (E_cached[i+1] - E_cached[i-1]) * idx;
}

// dE/dy
if (ydim == 1 || (((y == ydim - 1) || (Ms[i+xdim] == 0)) && ((y == 0) || (Ms[i-xdim] == 0)))) {
  dE_dy.Set(0.,0.,0.);
} else if (y == 0 || Ms[i-xdim] == 0) {
  dE_dy = (E_cached[i+xdim] - E) * idy1;
} else if (y == ydim-1 || Ms[i+xdim] == 0) {
  dE_dy = (E - E_cached[i-xdim]) * idy1;
} else {
  dE_dy = (E_cached[i+xdim] - E_cached[i-xdim]) * idy;
}

// dE/dz
if (zdim == 1 || (((z == zdim - 1) || (Ms[i+xydim] == 0)) && ((z == 0) || (Ms[i-xydim] == 0)))) {
  dE_dz.Set(0.,0.,0.);
} else if (z == 0 || Ms[i-xydim] == 0) {
   dE_dz = (E_cached[i+xydim] - E) * idz1;
} else if (z == zdim-1 || Ms[i+xydim] == 0) {
  dE_dz = (E - E_cached[i-xydim]) * idz1;
} else {
   dE_dz = (E_cached[i+xydim] - E_cached[i-xydim]) * idz;
}
// ===== КОНЕЦ ГРАДИЕНТОВ ЭЛЕКТРИЧЕСКОГО ПОЛЯ =====


      // ===== ВЫЧИСЛЕНИЕ ГРАДИЕНТОВ =====
      // dm/dx
      ThreeVector dm_dx(0.,0.,0.);
      if (xdim == 1 || (((x == xdim - 1) || (Ms[i+1] == 0)) && ((x == 0) || (Ms[i-1] == 0)))) {
        dm_dx.Set(0.,0.,0.);
      } else if (x == 0 || Ms[i-1] == 0) {
        dm_dx = (spin[i+1] - spin[i]) * idx1;
      } else if (x == xdim-1 || Ms[i+1] == 0) {
        dm_dx = (spin[i] - spin[i-1]) * idx1;
      } else {
        dm_dx = (spin[i+1] - spin[i-1]) * idx;
      }

      // dm/dy
      ThreeVector dm_dy(0.,0.,0.);
      if (ydim == 1 || (((y == ydim - 1) || (Ms[i+xdim] == 0)) && ((y == 0) || (Ms[i-xdim] == 0)))) {
        dm_dy.Set(0.,0.,0.);
      } else if (y == 0 || Ms[i-xdim] == 0) {
        dm_dy = (spin[i+xdim] - spin[i]) * idy1;
      } else if (y == ydim-1 || Ms[i+xdim] == 0) {
        dm_dy = (spin[i] - spin[i-xdim]) * idy1;
      } else {
        dm_dy = (spin[i+xdim] - spin[i-xdim]) * idy;
      }

      // dm/dz
      ThreeVector dm_dz(0.,0.,0.);
      if (zdim == 1 || (((z == zdim - 1) || (Ms[i+xydim] == 0)) && ((z == 0) || (Ms[i-xydim] == 0)))) {
        dm_dz.Set(0.,0.,0.);
      } else if (z == 0 || Ms[i-xydim] == 0) {
        dm_dz = (spin[i+xydim] - spin[i]) * idz1;
      } else if (z == zdim-1 || Ms[i+xydim] == 0) {
        dm_dz = (spin[i] - spin[i-xydim]) * idz1;
      } else {
        dm_dz = (spin[i+xydim] - spin[i-xydim]) * idz;
      }

      const ThreeVector P = FlexoMEPolarization(m,dm_dx,dm_dy,dm_dz,b1,b2);
      polarization[i] = P;
      polarization_x[i] = P.x;
      polarization_y[i] = P.y;
      polarization_z[i] = P.z;

      const ThreeVector normal(
          ((x == xdim-1 || Ms[i+1] == 0) ? 1. : 0.) - ((x == 0 || Ms[i-1] == 0) ? 1. : 0.),
          ((y == ydim-1 || Ms[i+xdim] == 0) ? 1. : 0.) - ((y == 0 || Ms[i-xdim] == 0) ? 1. : 0.),
          ((z == zdim-1 || Ms[i+xydim] == 0) ? 1. : 0.) - ((z == 0 || Ms[i-xydim] == 0) ? 1. : 0.));
      ThreeVector H_eff;
      OC_REAL8m ei;
      FlexoMECell(m,E,dm_dx,dm_dy,dm_dz,dE_dx,dE_dy,dE_dz,normal,
                   idx1,idy1,idz1,b1,b2,H_eff,ei);

      energy_sum += ei;
      if (ocedt.energy) (*ocedt.energy)[i] = ei;
      if (ocedt.energy_accum) (*ocedt.energy_accum)[i] += ei;

      OC_REAL8m hx = hmult * H_eff.x;
      OC_REAL8m hy = hmult * H_eff.y;
      OC_REAL8m hz = hmult * H_eff.z;

      if (ocedt.H) (*ocedt.H)[i] = ThreeVector(hx, hy, hz);
      if (ocedt.H_accum) (*ocedt.H_accum)[i] += ThreeVector(hx, hy, hz);

      OC_REAL8m tx = m.y * hz - m.z * hy;
      OC_REAL8m ty = m.z * hx - m.x * hz;
      OC_REAL8m tz = m.x * hy - m.y * hx;
      if (ocedt.mxH) (*ocedt.mxH)[i] = ThreeVector(tx, ty, tz);
      if (ocedt.mxH_accum) (*ocedt.mxH_accum)[i] += ThreeVector(tx, ty, tz);

      ++i; ++x;
    }
    x = 0;
    if ((++y) >= ydim) {
      y = 0;
      ++z;
    }
  }

  ocedtaux.energy_total_accum += energy_sum * cell_volume;
}

// GPU energy evaluations do not transfer polarization. Compute it for the
// requested state only when an output actually asks for it.
void FlexoMEEnergy::EnsurePolarization(const Oxs_SimState& state)
{
  if(!use_cuda || polarization_state == state.Id()) return;
  const auto* mesh = dynamic_cast<const Oxs_CommonRectangularMesh*>(state.mesh);
  if(!mesh) throw Oxs_ExtError(this,"Only RectangularMesh is supported.");
  polarization.AdjustSize(mesh);
  polarization_x.AdjustSize(mesh);
  polarization_y.AdjustSize(mesh);
  polarization_z.AdjustSize(mesh);
  const auto& ms = *state.Ms;
  const auto& spin = state.spin;
  const OC_INDEX nx = mesh->DimX(), ny = mesh->DimY(), nz = mesh->DimZ();
  const OC_INDEX xy = nx*ny;
  const OC_REAL8m ix=1./mesh->EdgeLengthX(), iy=1./mesh->EdgeLengthY(), iz=1./mesh->EdgeLengthZ();
  for(OC_INDEX i=0;i<mesh->Size();++i) {
    ThreeVector p(0,0,0);
    if(ms[i] != 0.0) {
      OC_INDEX x,y,z;
      mesh->GetCoords(i,x,y,z);
      p = FlexoMEPolarization(spin[i],
            FlexoMEDifference<ThreeVector>(spin,i,OC_INDEX(1),x>0 && ms[i-1]!=0,
                                           x+1<nx && ms[i+1]!=0,ix),
            FlexoMEDifference<ThreeVector>(spin,i,nx,y>0 && ms[i-nx]!=0,
                                           y+1<ny && ms[i+nx]!=0,iy),
            FlexoMEDifference<ThreeVector>(spin,i,xy,z>0 && ms[i-xy]!=0,
                                           z+1<nz && ms[i+xy]!=0,iz),b1,b2);
    }
    polarization[i] = p;
    polarization_x[i] = p.x;
    polarization_y[i] = p.y;
    polarization_z[i] = p.z;
  }
  polarization_state = state.Id();
}

void FlexoMEEnergy::UpdateDerivedOutputs(const Oxs_SimState& state)
{
  EnsurePolarization(state);
const Oxs_Mesh* mesh = state.mesh;
Px_output.cache.value = 0.0;
Py_output.cache.value = 0.0;
Pz_output.cache.value = 0.0;

Px_output.cache.state_id = 0;
Py_output.cache.state_id = 0;
Pz_output.cache.state_id = 0;

for(OC_INDEX i = 0; i < polarization.Size(); ++i) {
  OC_REAL8m vol = mesh->Volume(i);
  Px_output.cache.value += polarization_x[i] * vol;
  Py_output.cache.value += polarization_y[i] * vol;
  Pz_output.cache.value += polarization_z[i] * vol;
}

Px_output.cache.state_id = state.Id();
Py_output.cache.state_id = state.Id();
Pz_output.cache.state_id = state.Id();

P_total_output.cache.state_id = 0;
P_total_output.cache.value = sqrt(
  Px_output.cache.value * Px_output.cache.value +
  Py_output.cache.value * Py_output.cache.value +
  Pz_output.cache.value * Pz_output.cache.value
);
P_total_output.cache.state_id = state.Id();
}
void FlexoMEEnergy::FillPolarizationVectorOutput(const Oxs_SimState& state)
{
  EnsurePolarization(state);
  P_vector_output.cache.state_id = 0;
  P_vector_output.cache.value = polarization;
  P_vector_output.cache.state_id = state.Id();
}
void FlexoMEEnergy::FillIntegralPolarizationOutput(const Oxs_SimState& state)
{
  EnsurePolarization(state);
  // Вычисляем интегральную поляризацию
  ThreeVector P_int(0., 0., 0.);
  const Oxs_Mesh* mesh = state.mesh;
  for(OC_INDEX i = 0; i < polarization.Size(); ++i) {
    OC_REAL8m vol = mesh->Volume(i);
    P_int.x += polarization_x[i] * vol;
    P_int.y += polarization_y[i] * vol;
    P_int.z += polarization_z[i] * vol;
  }

  // Заполняем всё поле одинаковыми значениями
  P_integral_output.cache.state_id = 0;
  P_integral_output.cache.value.AdjustSize(state.mesh);
  for(OC_INDEX i = 0; i < P_integral_output.cache.value.Size(); ++i) {
    P_integral_output.cache.value[i] = P_int;
  }
  P_integral_output.cache.state_id = state.Id();
}
