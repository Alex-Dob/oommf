#include <string>
#include "flexomeenergy.h"
#include "rectangularmesh.h"

#ifdef OOMMF_OXS_CUDA

#include "flexomeenergy-cuda-api.h"
#include "cuda-spin-scope.h"

#include <climits>
#include <cstddef>
#include <type_traits>

class FlexoMECuda {
public:
  std::unique_ptr<FlexoMECudaPlan,decltype(&FlexoMECudaDestroy)> plan;
  std::shared_ptr<const Oxs_MeshValue<OC_REAL8m>> ms, inverse;
  Oxs_CudaDemagOutput layout;
  const double* output = nullptr;
  bool deferred = false;
  const double* partials = nullptr;

  FlexoMECuda(size_t n, const void* electric, char* error, size_t bytes)
    : plan(FlexoMECudaCreate(n,electric,error,bytes),FlexoMECudaDestroy),
      layout(n,false,false,false) {}
};

void FlexoMEEnergy::PrepareCuda(const Oxs_SimState& state,
                               const Oxs_ComputeEnergyDataThreaded& data) const
{
  if(!std::is_same<OC_REAL8m,double>::value || !std::is_standard_layout<ThreeVector>::value
     || sizeof(ThreeVector) != 3*sizeof(double) || offsetof(ThreeVector,x) != 0
     || offsetof(ThreeVector,y) != sizeof(double) || offsetof(ThreeVector,z) != 2*sizeof(double)) {
    throw Oxs_ExtError(this,"CUDA FlexoMEEnergy requires tightly packed double-precision vectors.");
  }
  const auto* mesh = dynamic_cast<const Oxs_CommonRectangularMesh*>(state.mesh);
  if(!mesh || mesh->Size() > INT_MAX) {
    throw Oxs_ExtError(this,"Unsupported mesh for CUDA FlexoMEEnergy.");
  }
  const OC_INDEX cells = mesh->Size();
  char error[512] = {};
  if(!cuda_plan) {
    auto candidate = std::make_shared<FlexoMECuda>(
        cells,static_cast<const Oxs_MeshValue<ThreeVector>&>(E_cached).GetPtr(),error,sizeof(error));
    if(!candidate->plan) throw Oxs_ExtError(this,std::string("CUDA FlexoMEEnergy initialization failed: ") + error);
    cuda_plan = std::move(candidate);
  }
  auto& cuda = *cuda_plan;
  if(cuda.ms != state.Ms || cuda.inverse != state.Ms_inverse) {
    if(!FlexoMECudaSetMaterial(cuda.plan.get(),state.Ms->GetPtr(),state.Ms_inverse->GetPtr(),
                               error,sizeof(error))) {
      throw Oxs_ExtError(this,std::string("CUDA FlexoMEEnergy failed: ") + error);
    }
    cuda.ms = state.Ms;
    cuda.inverse = state.Ms_inverse;
  }
  const FlexoMECudaGrid grid = {
    {static_cast<int>(mesh->DimX()),static_cast<int>(mesh->DimY()),static_cast<int>(mesh->DimZ())},
    1./mesh->EdgeLengthX(),1./mesh->EdgeLengthY(),1./mesh->EdgeLengthZ(),b1,b2,-1./MU0,
    edmi_boundary
  };
  cuda.layout = Oxs_CudaDemagOutput(cells,data.H || data.H_accum,
                                    data.energy || data.energy_accum,data.mxH || data.mxH_accum);
  const auto view = share_spins ? Oxs_CudaSpinScope::Get(state) : Oxs_CudaSpinScope::View{};
  const auto sum = share_spins ? Oxs_CudaSpinScope::GetSum(state) : Oxs_CudaSpinScope::SumView{};
  const bool can_sum = !data.H && !data.energy && !data.mxH
                       && sum.mask == cuda.layout.Mask() && sum.values == cuda.layout.partial;
  double* sum_output = can_sum ? sum.device_output : nullptr;
  const size_t partial_count = cuda.layout.count-cuda.layout.partial;
  const auto partials = sum_output
    ? Oxs_CudaSpinScope::ReservePartials(state,partial_count) : Oxs_CudaSpinScope::Partials{};
  bool reused = false;
  // RK stages have no valid host spin array. Only use the published view.
  const auto* host_spin = Oxs_CudaSpinScope::StageSpins(state) ? nullptr : state.spin.GetPtr();
  cuda.output = FlexoMECudaApply(cuda.plan.get(),host_spin,view.spins,view.device,
                                reused,sum_output,partials.device,cuda.deferred,grid,cuda.layout,error,sizeof(error));
  if(!cuda.output) throw Oxs_ExtError(this,std::string("CUDA FlexoMEEnergy failed: ") + error);
  if(partials.device && !cuda.deferred) Oxs_CudaSpinScope::CancelPartials(state,partial_count);
  cuda.partials = cuda.deferred && partials.host ? partials.host : cuda.output+cuda.layout.partial;
  if(share_spins) {
    ++shared_spin_calls;
    if(reused) ++reused_spin_uploads;
    if(cuda.deferred) ++summed_output_calls;
  }
}

void FlexoMEEnergy::CopyCudaRange(Oxs_ComputeEnergyDataThreaded& data, OC_INDEX first,
                                 OC_INDEX last) const
{
  const auto& cuda = *cuda_plan;
  if(cuda.deferred) return;
  const auto& layout = cuda.layout;
  const auto absent = Oxs_CudaDemagOutput::Absent;
  const OC_INDEX n = polarization.Size();
  for(OC_INDEX i=first;i<last;++i) {
    if(layout.energy != absent) {
      const double energy = cuda.output[layout.energy+i];
      if(data.energy) (*data.energy)[i] = energy;
      if(data.energy_accum) (*data.energy_accum)[i] += energy;
    }
    if(layout.field != absent) {
      const double* h = cuda.output+layout.field+i;
      const ThreeVector field(h[0],h[n],h[2*n]);
      if(data.H) (*data.H)[i] = field;
      if(data.H_accum) (*data.H_accum)[i] += field;
    }
    if(layout.torque != absent) {
      const double* t = cuda.output+layout.torque+i;
      const ThreeVector torque(t[0],t[n],t[2*n]);
      if(data.mxH) (*data.mxH)[i] = torque;
      if(data.mxH_accum) (*data.mxH_accum)[i] += torque;
    }
  }
}

void FlexoMEEnergy::FinalizeCuda(const Oxs_SimState& state,
                                 Oxs_ComputeEnergyDataThreadedAux& data) const
{
  const auto& cuda = *cuda_plan;
  Oxs_Energy::SUMTYPE energy = 0.0;
  for(size_t i=0;i<cuda.layout.count-cuda.layout.partial;++i) energy += cuda.partials[i];
  data.energy_total_accum += energy * state.mesh->Volume(0);
}

#else

void FlexoMEEnergy::PrepareCuda(const Oxs_SimState&, const Oxs_ComputeEnergyDataThreaded&) const
{
  throw Oxs_ExtError(this,"This Oxs executable was built without CUDA support. Rebuild with make cuda-demag.");
}

void FlexoMEEnergy::CopyCudaRange(Oxs_ComputeEnergyDataThreaded&, OC_INDEX, OC_INDEX) const {}
void FlexoMEEnergy::FinalizeCuda(const Oxs_SimState&, Oxs_ComputeEnergyDataThreadedAux&) const {}

#endif
