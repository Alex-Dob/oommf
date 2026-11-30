#include <string>
#include <cstdio>
#include "flexomeenergy.h"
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
{}

OC_BOOL FlexoMEEnergy::Init()
{
  mesh_id = 0;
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
  }
}

void FlexoMEEnergy::ComputeEnergyChunkFinalize(
  const Oxs_SimState& state,
  Oxs_ComputeEnergyDataThreaded& ocedt,
  Oc_AlignedVector<Oxs_ComputeEnergyDataThreadedAux>& thread_ocedtaux,
  int number_of_threads) const
{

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

      // Дивергенция
      OC_REAL8m div_m = dm_dx.x + dm_dy.y + dm_dz.z;

      // Ротор
      ThreeVector rot_m(
        dm_dy.z - dm_dz.y,
        dm_dz.x - dm_dx.z,
        dm_dx.y - dm_dy.x
      );

      // ===== КОНЕЦ ВЫЧИСЛЕНИЯ ГРАДИЕНТОВ =====

      // ===== ВЫЧИСЛЕНИЕ ПОЛЯРИЗАЦИИ =====
      ThreeVector m_cross_rotm(
        m.y * rot_m.z - m.z * rot_m.y,
        m.z * rot_m.x - m.x * rot_m.z,
        m.x * rot_m.y - m.y * rot_m.x
      );

      // Поляризация P = -b1 * m * div(m) - b2 * (m × rot(m))
      ThreeVector P(
        -b1 * m.x * div_m - b2 * m_cross_rotm.x,
        -b1 * m.y * div_m - b2 * m_cross_rotm.y,
        -b1 * m.z * div_m - b2 * m_cross_rotm.z
      );

      // Сохраняем поляризацию
      polarization[i] = P;
      polarization_x[i] = P.x;
      polarization_y[i] = P.y;
      polarization_z[i] = P.z;

      // ===== КОНЕЦ ВЫЧИСЛЕНИЯ ПОЛЯРИЗАЦИИ =====

      // ===== ВЫЧИСЛЕНИЕ ЭФФЕКТИВНОГО ПОЛЯ =====
      // dE/dmx
      OC_REAL8m Hx =
          + (b1 + b2) * E.x * (dm_dy.y + dm_dz.z)                    // (b1+b2)*Ex*(my_y + mz_z)
          + b2 * m.y * dE_dy.x                                        // b2*my*Ex_y
          - m.x * (b2 * (dE_dz.z + dE_dy.y) + b1 * dE_dx.x)          // -mx*(b2*(Ez_z+Ey_y) + b1*Ex_x)
          - b1 * m.y * dE_dx.y                                        // -b1*my*Ey_x
          + m.z * (b2 * dE_dz.x - b1 * dE_dx.z)                      // +mz*(b2*Ex_z - b1*Ez_x)
          - (b1 + b2) * E.y * dm_dx.y                                 // -(b1+b2)*Ey*my_x
          - (b1 + b2) * E.z * dm_dx.z;                                // -(b1+b2)*Ez*mz_x

      // dE/dmy
 OC_REAL8m Hy =
          + b1 * (E.y * dm_dz.z                                    // b1*Ey*mz_z
                  - m.x * dE_dy.x                                   // - b1*mx*Ex_y
                  - E.x * dm_dy.x - E.z * dm_dy.z)                 // - b1*Ex*mx_y - b1*Ez*mz_y
          + m.z * (b2 * dE_dz.y - b1 * dE_dy.z)                   // + mz*(b2*Ey_z - b1*Ez_y)
          - m.y * (b1 * dE_dy.y + b2 * (dE_dz.z + dE_dx.x))       // - my*(b1*Ey_y + b2*(Ez_z+Ex_x))
          + b2 * (E.y * dm_dz.z - E.x * dm_dy.x - E.z * dm_dy.z   // + b2*(Ey*mz_z - Ex*mx_y - Ez*mz_y
                  + m.x * dE_dx.y)                                  //       + mx*Ey_x)
          + (b1 + b2) * E.y * dm_dx.x;                             // + (b1+b2)*Ey*mx_x

      // dE/dmz
      OC_REAL8m Hz =
          - b1 * m.z * dE_dz.z                                        // -b1*mz*Ez_z
          - (b1 + b2) * E.x * dm_dz.x                                 // -(b1+b2)*Ex*mx_z
          - (b1 + b2) * E.y * dm_dz.y                                 // -(b1+b2)*Ey*my_z
          - b2 * m.z * dE_dy.y                                        // -b2*mz*Ey_y
          + m.y * (-b1 * dE_dz.y + b2 * dE_dy.z)                     // +my*(-b1*Ey_z + b2*Ez_y)
          + (b1 + b2) * E.z * dm_dy.y                                 // +(b1+b2)*Ez*my_y
          - b2 * m.z * dE_dx.x                                        // -b2*mz*Ex_x
          + m.x * (-b1 * dE_dz.x + b2 * dE_dx.z)                     // +mx*(-b1*Ex_z + b2*Ez_x)
          + (b1 + b2) * E.z * dm_dx.x;                                // +(b1+b2)*Ez*mx_x

    // Учитываем граничные условия на поверхности
      ThreeVector normal(0, 0, 0);
     if (x == 0 || Ms[i-1] == 0) {
       normal += ThreeVector (-1, 0, 0);
      }
     if (x == xdim-1 || Ms[i+1] == 0) {
       normal += ThreeVector (1, 0, 0);
      }
     if (y == 0 || Ms[i-xdim] == 0) {
       normal += ThreeVector (0, -1, 0);
      }
     if (y == ydim-1 || Ms[i+xdim] == 0) {
       normal += ThreeVector (0, 1, 0);
      }
     if (z == 0 || Ms[i-xydim] == 0) {
       normal += ThreeVector (0, 0, -1);
      }
     if (z == zdim-1 || Ms[i+xydim] == 0) {
       normal += ThreeVector (0, 0, 1);
      }
    if (normal.x * normal.x + normal.y * normal.y + normal.z * normal.z > 0) {

      Hx += b1*(normal.x * idx1 * E.x * m.x + normal.x * idx1 * E.y * m.y +
            normal.x * idx1 * E.z * m.z) +
            b2*(normal.y * idy1 * E.y *m.x + normal.z * idz1 * E.z * m.x -
            E.x * (normal.y * idy1 * m.y + normal.z * idz1 * m.z));
      Hy += b2 * (-normal.x * idx1 * E.y * m.x + normal.x * idx1 * E.x * m.y +
            normal.z * idz1 * E.z * m.y - normal.z * idz1 * E.y * m.z) +
            b1 * (normal.y * idy1 * E.x * m.x + normal.y * idy1 * E.y * m.y +
            normal.y * idy1 * E.z * m.z);
      Hz += b2 * (-normal.x * idx1 * E.z * m.x - normal.y * idy1 * E.z * m.y +
            normal.x * idx1 * E.x * m.z + normal.y * idy1 * E.y * m.z) +
            b1 * (normal.z * idz1 * E.x * m.x + normal.z * idz1 * E.y * m.y +
            normal.z * idz1 * E.z * m.z);
      }
      ThreeVector H_eff(Hx, Hy, Hz);
      // ===== КОНЕЦ ВЫЧИСЛЕНИЯ ЭФФЕКТИВНОГО ПОЛЯ =====

      // ===== ЭНЕРГИЯ =====
      OC_REAL8m Edotm = E.x * m.x + E.y * m.y + E.z * m.z;
      OC_REAL8m Edot_mcrossrotm = E.x * m_cross_rotm.x + E.y * m_cross_rotm.y + E.z * m_cross_rotm.z;
      OC_REAL8m ei = (b1 * Edotm * div_m + b2 * Edot_mcrossrotm);

      // ===== КОНЕЦ ЭНЕРГИИ =====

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

void FlexoMEEnergy::UpdateDerivedOutputs(const Oxs_SimState& state)
{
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
  P_vector_output.cache.state_id = 0;
  P_vector_output.cache.value = polarization;
  P_vector_output.cache.state_id = state.Id();
}
void FlexoMEEnergy::FillIntegralPolarizationOutput(const Oxs_SimState& state)
{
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
