#include <string>
#include "rectangularmesh.h"
#include "uniformexchange.h"

#ifdef OOMMF_OXS_CUDA

#include "uniformexchange-cuda-api.h"
#include "cuda-spin-scope.h"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <type_traits>

class Oxs_UniformExchangeCuda {
public:
  const OC_INDEX cells;
  const std::unique_ptr<Oxs_CudaExchangePlan,decltype(&Oxs_CudaExchangeDestroy)> plan;
  std::shared_ptr<const Oxs_MeshValue<OC_REAL8m>> cached_ms_inverse;
  Oxs_CudaDemagOutput layout;
  const double* output = nullptr;
  bool deferred = false;
  const double* partials = nullptr;

  Oxs_UniformExchangeCuda(OC_INDEX size, char* error, size_t error_size)
    : cells(size), plan(Oxs_CudaExchangeCreate(size,error,error_size),
                        Oxs_CudaExchangeDestroy),
      layout(size,false,false,false) {}
};

void Oxs_UniformExchange::PrepareCuda(const Oxs_SimState& state,
                                      const Oxs_CommonRectangularMesh& mesh,
                                      const Oxs_ComputeEnergyDataThreaded& data) const
{
  if(!std::is_same<OC_REAL8m,double>::value
     || !std::is_standard_layout<ThreeVector>::value
     || sizeof(ThreeVector) != 3*sizeof(double)
     || offsetof(ThreeVector,x) != 0
     || offsetof(ThreeVector,y) != sizeof(double)
     || offsetof(ThreeVector,z) != 2*sizeof(double)) {
    throw Oxs_ExtError(this,"CUDA exchange requires tightly packed double-precision spins.");
  }
  const auto* periodic = dynamic_cast<const Oxs_PeriodicRectangularMesh*>(&mesh);
  if(!periodic && !dynamic_cast<const Oxs_RectangularMesh*>(&mesh)) {
    throw Oxs_ExtError(this,"CUDA exchange requires a rectangular mesh.");
  }
  const OC_INDEX cells = mesh.Size();
  if(cells > INT_MAX) {
    throw Oxs_ExtError(this,"Mesh exceeds CUDA exchange dimensions.");
  }
  char error[512] = {};
  if(!cuda_exchange || cuda_exchange->cells != cells) {
    auto next = std::make_shared<Oxs_UniformExchangeCuda>(cells,error,sizeof(error));
    if(!next->plan) throw Oxs_ExtError(this,std::string("CUDA exchange initialization failed: ") + error);
    cuda_exchange = std::move(next);
  }
  auto& cuda = *cuda_exchange;
  if(cuda.cached_ms_inverse != state.Ms_inverse) {
    if(!Oxs_CudaExchangeSetMsInverse(cuda.plan.get(),state.Ms_inverse->GetPtr(),
                                     error,sizeof(error))) {
      throw Oxs_ExtError(this,std::string("CUDA exchange calculation failed: ") + error);
    }
    cuda.cached_ms_inverse = state.Ms_inverse;
  }

  const double dx = mesh.EdgeLengthX(), dy = mesh.EdgeLengthY(), dz = mesh.EdgeLengthZ();
  const Oxs_CudaExchangeMesh grid = {
    {static_cast<int>(mesh.DimX()),static_cast<int>(mesh.DimY()),static_cast<int>(mesh.DimZ())},
    {periodic && periodic->IsPeriodicX(),periodic && periodic->IsPeriodicY(),
     periodic && periodic->IsPeriodicZ()},
    {-A/(dx*dx),-A/(dy*dy),-A/(dz*dz)}
  };
  cuda.layout = Oxs_CudaDemagOutput(cells,data.H || data.H_accum,
                                    data.energy || data.energy_accum,
                                    data.mxH || data.mxH_accum);
  const auto view = share_spins ? Oxs_CudaSpinScope::Get(state) : Oxs_CudaSpinScope::View{};
  const auto sum = share_spins ? Oxs_CudaSpinScope::GetSum(state) : Oxs_CudaSpinScope::SumView{};
  const bool can_sum = !data.H && !data.energy && !data.mxH
                       && sum.mask == cuda.layout.Mask() && sum.values == cuda.layout.partial;
  double* sum_output = can_sum ? sum.device_output : nullptr;
  const size_t partial_count = 2*(cuda.layout.count-cuda.layout.partial);
  const auto partials = sum_output
    ? Oxs_CudaSpinScope::ReservePartials(state,partial_count) : Oxs_CudaSpinScope::Partials{};
  bool reused = false;
  // RK stages have no valid host spin array. Only use the published view.
  const auto* host_spin = Oxs_CudaSpinScope::StageSpins(state) ? nullptr : state.spin.GetPtr();
  cuda.output = Oxs_CudaExchangeApply(cuda.plan.get(),host_spin,
                                    view.spins,view.device,reused,sum_output,partials.device,cuda.deferred,grid,
                                    -2.0/MU0,cuda.layout,error,sizeof(error));
  if(!cuda.output) throw Oxs_ExtError(this,std::string("CUDA exchange calculation failed: ") + error);
  if(partials.device && !cuda.deferred) Oxs_CudaSpinScope::CancelPartials(state,partial_count);
  cuda.partials = cuda.deferred && partials.host ? partials.host : cuda.output+cuda.layout.partial;
  if(share_spins) {
    ++shared_spin_calls;
    if(reused) ++reused_spin_uploads;
    if(cuda.deferred) ++summed_output_calls;
  }
}

void Oxs_UniformExchange::CopyCudaRange(Oxs_ComputeEnergyDataThreaded& data,
                                       OC_INDEX first, OC_INDEX last) const
{
  const auto& cuda = *cuda_exchange;
  if(cuda.deferred) return;
  const auto& layout = cuda.layout;
  const OC_INDEX n = cuda.cells;
  if(layout.energy != Oxs_CudaDemagOutput::Absent) {
    const double* energy = cuda.output+layout.energy;
    for(OC_INDEX i=first;i<last;++i) {
      if(data.energy) (*data.energy)[i] = energy[i];
      if(data.energy_accum) (*data.energy_accum)[i] += energy[i];
    }
  }
  if(layout.field != Oxs_CudaDemagOutput::Absent) {
    const double* h = cuda.output+layout.field;
    for(OC_INDEX i=first;i<last;++i) {
      const ThreeVector field(h[i],h[n+i],h[2*n+i]);
      if(data.H) (*data.H)[i] = field;
      if(data.H_accum) (*data.H_accum)[i] += field;
    }
  }
  if(layout.torque != Oxs_CudaDemagOutput::Absent) {
    const double* t = cuda.output+layout.torque;
    for(OC_INDEX i=first;i<last;++i) {
      const ThreeVector torque(t[i],t[n+i],t[2*n+i]);
      if(data.mxH) (*data.mxH)[i] = torque;
      if(data.mxH_accum) (*data.mxH_accum)[i] += torque;
    }
  }
}

void Oxs_UniformExchange::FinalizeCuda(const Oxs_SimState& state,
                                       Oxs_ComputeEnergyDataThreadedAux& data) const
{
  const auto& cuda = *cuda_exchange;
  const auto& layout = cuda.layout;
  const size_t blocks = layout.count-layout.partial;
  Oxs_Energy::SUMTYPE energy = 0.0;
  double maxdiff = 0.0;
  for(size_t i=0;i<blocks;++i) {
    energy += cuda.partials[i];
    maxdiff = std::max(maxdiff,cuda.partials[blocks+i]);
  }
  data.energy_total_accum += energy * state.mesh->Volume(0);
  maxdot[0] = maxdiff;
}

#else

void Oxs_UniformExchange::PrepareCuda(const Oxs_SimState&,
                                      const Oxs_CommonRectangularMesh&,
                                      const Oxs_ComputeEnergyDataThreaded&) const
{
  throw Oxs_ExtError(this,"This Oxs executable was built without CUDA support. Rebuild with make cuda-demag.");
}

// The CPU-only build rejects the setup before reaching either of these.
void Oxs_UniformExchange::CopyCudaRange(Oxs_ComputeEnergyDataThreaded&, OC_INDEX, OC_INDEX) const {}
void Oxs_UniformExchange::FinalizeCuda(const Oxs_SimState&, Oxs_ComputeEnergyDataThreadedAux&) const {}

#endif
