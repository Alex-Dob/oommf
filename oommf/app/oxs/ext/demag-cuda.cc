#include "demag.h"

#ifdef __linux__

#include <climits>
#include <cstdlib>
#include <dlfcn.h>
#include <vector>

#include "demag-cuda-api.h"

OC_USE_STRING;

namespace {

class DemagCudaLibrary {
public:
  explicit DemagCudaLibrary(const Oxs_Demag* owner)
  {
    const char* path = std::getenv("OOMMF_DEMAG_CUDA_LIBRARY");
    if(!path || path[0] != '/') {
      throw Oxs_ExtError(owner,
                         "Set OOMMF_DEMAG_CUDA_LIBRARY to the absolute path"
                         " of the Demag CUDA library.");
    }
    handle = dlopen(path,RTLD_NOW | RTLD_LOCAL);
    if(!handle) {
      throw Oxs_ExtError(owner,String("Unable to load Demag CUDA library: ")
                         + dlerror());
    }
  }

  ~DemagCudaLibrary() { dlclose(handle); }

  template <typename Function>
  Function* Load(const Oxs_Demag* owner, const char* name) const
  {
    void* address = dlsym(handle,name);
    if(!address) {
      throw Oxs_ExtError(owner,String("Demag CUDA library is missing ") + name);
    }
    return reinterpret_cast<Function*>(address);
  }

  DemagCudaLibrary(const DemagCudaLibrary&) = delete;
  DemagCudaLibrary& operator=(const DemagCudaLibrary&) = delete;

private:
  void* handle;
};

} // namespace

class Oxs_DemagCuda {
public:
  Oxs_DemagCuda(const Oxs_Demag* owner, Oxs_CudaDemagGrid mesh,
                Oxs_CudaDemagGrid fft,
                const std::vector<Oxs_CudaDemagTensor>& tensor, size_t size)
    : library(owner),
      apply(library.Load<decltype(Oxs_CudaDemagApply_v1)>(
                owner,"Oxs_CudaDemagApply_v1")),
      plan(nullptr,library.Load<decltype(Oxs_CudaDemagDestroy_v1)>(
                       owner,"Oxs_CudaDemagDestroy_v1")),
      buffer(3*size)
  {
    const auto create = library.Load<decltype(Oxs_CudaDemagCreate_v1)>(
        owner,"Oxs_CudaDemagCreate_v1");
    char error[512] = {};
    plan.reset(create(mesh,fft,tensor.data(),error,sizeof(error)));
    if(!plan) {
      throw Oxs_ExtError(owner,String("Demag CUDA initialization failed: ")
                         + error);
    }
  }

  void Compute(const Oxs_Demag* owner, const Oxs_SimState& state,
               Oxs_ComputeEnergyData& oced)
  {
    const Oxs_MeshValue<ThreeVector>& spin = state.spin;
    const Oxs_MeshValue<OC_REAL8m>& Ms = *state.Ms;
    const OC_INDEX size = Ms.Size();
    double* const x = buffer.data();
    double* const y = x + size;
    double* const z = y + size;
    for(OC_INDEX i=0; i<size; ++i) {
      x[i] = Ms[i]*spin[i].x;
      y[i] = Ms[i]*spin[i].y;
      z[i] = Ms[i]*spin[i].z;
    }

    char error[512] = {};
    if(!apply(plan.get(),x,error,sizeof(error))) {
      throw Oxs_ExtError(owner,String("Demag CUDA calculation failed: ")
                         + error);
    }

    Oxs_Energy::SUMTYPE sum = 0.0;
    for(OC_INDEX i=0; i<size; ++i) {
      const ThreeVector field(x[i],y[i],z[i]);
      const ThreeVector torque = spin[i]^field;
      const OC_REAL8m energy = -0.5 * MU0 * Ms[i] * (spin[i]*field);
      sum += energy;
      if(oced.H)                 (*oced.H)[i] = field;
      if(oced.H_accum)     (*oced.H_accum)[i] += field;
      if(oced.energy)       (*oced.energy)[i] = energy;
      if(oced.energy_accum) (*oced.energy_accum)[i] += energy;
      if(oced.mxH)             (*oced.mxH)[i] = torque;
      if(oced.mxH_accum) (*oced.mxH_accum)[i] += torque;
    }
    oced.energy_sum = sum * state.mesh->Volume(0);
    oced.pE_pt = 0.0;
  }

private:
  DemagCudaLibrary library;
  decltype(&Oxs_CudaDemagApply_v1) apply;
  std::unique_ptr<Oxs_CudaDemagPlan,decltype(&Oxs_CudaDemagDestroy_v1)> plan;
  std::vector<double> buffer;
};

void Oxs_Demag::ComputeEnergyCuda(const Oxs_SimState& state,
                                 Oxs_ComputeEnergyData& oced) const
{
  const OC_INDEX size = state.Ms->Size();
  if(size == 0) {
    oced.energy_sum = 0.0;
    oced.pE_pt = 0.0;
    return;
  }
  if(!cuda_demag) {
    const OC_INDEX nx = cdimx == 1 ? 1 : 2*(cdimx-1);
    if(nx > INT_MAX || cdimy > INT_MAX || cdimz > INT_MAX
       || INT_MAX / nx / cdimy < cdimz) {
      throw Oxs_ExtError(this,"Demag FFT grid exceeds cuFFT plan dimensions.");
    }
    const Oxs_CudaDemagGrid fft = {
      static_cast<int>(nx),static_cast<int>(cdimy),static_cast<int>(cdimz)
    };
    const Oxs_CudaDemagGrid mesh = {
      static_cast<int>(rdimx),static_cast<int>(rdimy),static_cast<int>(rdimz)
    };

    // Oxs real inverse FFT scales a nontrivial x dimension by nx/2,
    // while cuFFT scales it by nx. The y and z factors match.
    const double scale = nx > 1 ? 0.5 : 1.0;
    std::vector<Oxs_CudaDemagTensor> tensor;
    tensor.reserve(adimx*adimy*adimz);
    for(OC_INDEX z=0; z<adimz; ++z) {
      for(OC_INDEX y=0; y<adimy; ++y) {
        for(OC_INDEX x=0; x<adimx; ++x) {
#if OOMMF_THREADS
          const A_coefs& a = A[(x*adimz+z)*adimy+y];
#else
          const A_coefs& a = A[(z*adimy+y)*adimx+x];
#endif
          tensor.push_back({scale*a.A00,scale*a.A01,scale*a.A02,
                            scale*a.A11,scale*a.A12,scale*a.A22});
        }
      }
    }
    cuda_demag = std::make_shared<Oxs_DemagCuda>(this,mesh,fft,tensor,size);
  }
  cuda_demag->Compute(this,state,oced);
}

#else

void Oxs_Demag::ComputeEnergyCuda(const Oxs_SimState&,
                                 Oxs_ComputeEnergyData&) const
{
  throw Oxs_ExtError(this,"The Demag CUDA backend requires Linux.");
}

#endif
