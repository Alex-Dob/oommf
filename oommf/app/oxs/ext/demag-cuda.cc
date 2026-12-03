#include <string>
#include "demag.h"

#ifdef OOMMF_OXS_CUDA

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstddef>
#include <cstring>
#include <type_traits>
#include <vector>

#include "demag-cuda-api.h"
#include "cuda-spin-scope.h"
#include "oxsthread.h"

namespace {
// Includes all still-registered arrays, including blocks kept in the mesh pool.
size_t registered_spin_bytes = 0;

struct RegisteredSpinPages {
  void* address = nullptr;
  size_t bytes = 0;
  ~RegisteredSpinPages() {
    if(address) {
      Oxs_CudaDemagUnregisterHost(address);
      registered_spin_bytes -= bytes;
    }
  }
};
}

class Oxs_DemagCuda {
  static size_t OutputCapacity(size_t size, bool post, bool merge)
  {
    if(!post) return 3*size;
    const Oxs_CudaDemagOutput full(size,true,true,true);
    return merge ? full.partial+full.MergedPartialCapacity() : full.count;
  }
public:
  Oxs_DemagCuda(const Oxs_Demag* owner, Oxs_CudaDemagGrid mesh,
                Oxs_CudaDemagGrid fft,
                const std::vector<Oxs_CudaDemagTensor>& tensor, size_t size,
                bool profile, bool pinned, int requested_threads,
                bool gpu_pack, bool gpu_post, bool merge_partials)
    : plan(nullptr,Oxs_CudaDemagDestroy),
      buffer(pinned ? 0 : OutputCapacity(size,gpu_post,merge_partials)),
      host_threads(static_cast<int>(std::min<size_t>(
          size,std::min(requested_threads,Oc_GetMaxThreadCount())))),
      energy_sums(host_threads), pack_on_gpu(gpu_pack), post_on_gpu(gpu_post),
      pinned_buffer(pinned), merge_partials(merge_partials)
  {
    if(pack_on_gpu && (!std::is_same<OC_REAL8m,double>::value
                       || !std::is_standard_layout<ThreeVector>::value
                       || !std::is_trivially_copyable<ThreeVector>::value
                       || sizeof(ThreeVector) != 3*sizeof(double)
                       || offsetof(ThreeVector,x) != 0
                       || offsetof(ThreeVector,y) != sizeof(double)
                       || offsetof(ThreeVector,z) != 2*sizeof(double))) {
      throw Oxs_ExtError(owner,"GPU packing requires tightly packed double-precision spins.");
    }
    char error[512] = {};
    plan.reset(Oxs_CudaDemagCreate(mesh,fft,tensor.data(),profile,pinned,
                                  pack_on_gpu,post_on_gpu,merge_partials,error,sizeof(error)));
    if(!plan) {
      throw Oxs_ExtError(owner,std::string("Demag CUDA initialization failed: ")
                         + error);
    }
  }

  void Compute(const Oxs_Demag* owner, const Oxs_SimState& state,
               Oxs_ComputeEnergyData& oced, Oxs_CudaDemagTiming* timing,
               bool share_spins, bool sum_outputs, bool direct_spin_upload,
               size_t registration_limit, bool pack_sum_outputs)
  {
    using Clock = std::chrono::steady_clock;
    auto start = timing ? Clock::now() : Clock::time_point{};
    const Oxs_MeshValue<ThreeVector>& spin = state.spin;
    const Oxs_MeshValue<OC_REAL8m>& Ms = *state.Ms;
    const OC_INDEX size = Ms.Size();
    double* const x = buffer.empty() ? Oxs_CudaDemagPinnedBuffer(plan.get())
                                    : buffer.data();
    double* const y = x + size;
    double* const z = y + size;
    const void* input = x;
    const void* device_input = Oxs_CudaSpinScope::StageSpins(state);
    if(device_input) {
      timing = nullptr;
    } else if(pack_on_gpu) {
      input = spin.GetPtr();
      if(registration_limit) {
        ++spin_uploads;
        if(RegisterSpinPages(spin,registration_limit)) ++registered_uploads;
      }
      // Oxs_CudaDemagApply copies the contiguous spin array using cudaMemcpy.
      // Keep the pinned buffer available for downloads in either upload mode.
      if(pinned_buffer && !direct_spin_upload) {
        std::memcpy(x,input,3*size*sizeof(double));
        input = x;
      }
    } else {
      Oxs_RunStaticThreaded(size,host_threads,[&](int, OC_INDEX first, OC_INDEX last) {
        for(OC_INDEX i=first; i<last; ++i) {
          x[i] = Ms[i]*spin[i].x;
          y[i] = Ms[i]*spin[i].y;
          z[i] = Ms[i]*spin[i].z;
        }
      });
    }

    if(timing) {
      const auto now = Clock::now();
      timing->pack_seconds += std::chrono::duration<double>(now - start).count();
      start = now;
    }
    char error[512] = {};
    // SimState shares immutable Ms arrays between integration states.
    if(pack_on_gpu && cached_ms != state.Ms) {
      if(!Oxs_CudaDemagSetMs(plan.get(),Ms.GetPtr(),error,sizeof(error))) {
        throw Oxs_ExtError(owner,std::string("Demag CUDA calculation failed: ") + error);
      }
      cached_ms = state.Ms;
    }
    const Oxs_CudaDemagOutput layout(size,oced.H || oced.H_accum,
                                      oced.energy || oced.energy_accum,
                                      oced.mxH || oced.mxH_accum);
    const bool defer = sum_outputs && layout.partial > 0 && Oxs_CudaSpinScope::CanStartSum(state);
    const bool defer_partials = defer && merge_partials;
    if(!Oxs_CudaDemagApply(plan.get(),input,device_input,x,post_on_gpu ? &layout : nullptr,
                           -0.5*MU0,defer,defer_partials,timing,error,sizeof(error))) {
      throw Oxs_ExtError(owner,std::string("Demag CUDA calculation failed: ")
                         + error);
    }

    if(defer) {
      Oxs_CudaSpinScope::SumView sum;
      sum.device_output = Oxs_CudaDemagDeviceOutput(plan.get());
      sum.values = layout.partial;
      sum.mask = layout.Mask();
      if(defer_partials) {
        sum.producer_partials = layout.count-layout.partial;
        sum.partial_capacity = layout.MergedPartialCapacity();
      }
      Oxs_CudaSpinScope::PublishSum(state,sum,x,plan.get(),Oxs_CudaDemagDownloadOutput,
                                   pack_sum_outputs);
    }

    if(share_spins) {
      Oxs_CudaSpinScope::View view;
      view.spins = Oxs_CudaDemagDeviceSpins(plan.get(),view.device);
      if(device_input) view.spins = device_input;
      Oxs_CudaSpinScope::Publish(state,view);
    }

    if(timing) {
      const auto now = Clock::now();
      timing->apply_seconds += std::chrono::duration<double>(now - start).count();
      start = now;
    }
    Oxs_Energy::SUMTYPE sum = 0.0;
    if(post_on_gpu) {
      const auto absent = Oxs_CudaDemagOutput::Absent;
      if(!defer) Oxs_RunStaticThreaded(size,host_threads,[&](int, OC_INDEX first, OC_INDEX last) {
        for(OC_INDEX i=first; i<last; ++i) {
          if(layout.field != absent) {
            const double* h = x + layout.field + i;
            const ThreeVector field(h[0],h[size],h[2*size]);
            if(oced.H) (*oced.H)[i] = field;
            if(oced.H_accum) (*oced.H_accum)[i] += field;
          }
          if(layout.energy != absent) {
            const double energy = x[layout.energy+i];
            if(oced.energy) (*oced.energy)[i] = energy;
            if(oced.energy_accum) (*oced.energy_accum)[i] += energy;
          }
          if(layout.torque != absent) {
            const double* t = x + layout.torque + i;
            const ThreeVector torque(t[0],t[size],t[2*size]);
            if(oced.mxH) (*oced.mxH)[i] = torque;
            if(oced.mxH_accum) (*oced.mxH_accum)[i] += torque;
          }
        }
      });
      if(!defer_partials) for(size_t i=layout.partial; i<layout.count; ++i) sum += x[i];
    } else {
      Oxs_RunStaticThreaded(size,host_threads,[&](int thread, OC_INDEX first, OC_INDEX last) {
        Oxs_Energy::SUMTYPE local_sum = 0.0;
        for(OC_INDEX i=first; i<last; ++i) {
          const ThreeVector field(x[i],y[i],z[i]);
          const ThreeVector torque = spin[i]^field;
          const OC_REAL8m energy = -0.5 * MU0 * Ms[i] * (spin[i]*field);
          local_sum += energy;
          if(oced.H)                 (*oced.H)[i] = field;
          if(oced.H_accum)     (*oced.H_accum)[i] += field;
          if(oced.energy)       (*oced.energy)[i] = energy;
          if(oced.energy_accum) (*oced.energy_accum)[i] += energy;
          if(oced.mxH)             (*oced.mxH)[i] = torque;
          if(oced.mxH_accum) (*oced.mxH_accum)[i] += torque;
        }
        energy_sums[thread] = local_sum;
      });
      // Combine compensated sums in fixed block order.
      sum = energy_sums.front();
      for(int thread=1; thread<host_threads; ++thread) sum += energy_sums[thread];
    }
    oced.energy_sum = sum * state.mesh->Volume(0);
    oced.pE_pt = 0.0;
    if(timing) {
      timing->post_seconds += std::chrono::duration<double>(Clock::now() - start).count();
    }
  }

  ~Oxs_DemagCuda() {
    if(spin_uploads) {
      fprintf(stderr,"OXS_DEMAG_REGISTERED_SPINS %llu %llu\n",
              registered_uploads,spin_uploads);
    }
  }

private:
  bool RegisterSpinPages(const Oxs_MeshValue<ThreeVector>& spin, size_t limit) {
    const auto* block = spin.GetArrayBlock();
    if(block->PageRegistration()) return true;
    if(registration_failed || registered_spin_bytes >= limit) return false;

    const size_t bytes = block->RegisterableBytes();
    if(!bytes || bytes > limit-registered_spin_bytes) return false;

    auto registration = std::make_shared<RegisteredSpinPages>();
    void* address = const_cast<ThreeVector*>(spin.GetPtr());
    if(!Oxs_CudaDemagRegisterHost(address,bytes)) {
      registration_failed = true;
      return false;
    }
    registration->address = address;
    registration->bytes = bytes;
    registered_spin_bytes += bytes;
    block->SetPageRegistration(std::move(registration));
    return true;
  }

  unsigned long long spin_uploads = 0;
  unsigned long long registered_uploads = 0;
  bool registration_failed = false;
  std::unique_ptr<Oxs_CudaDemagPlan,decltype(&Oxs_CudaDemagDestroy)> plan;
  std::vector<double> buffer;
  const int host_threads;
  std::vector<Oxs_Energy::SUMTYPE> energy_sums;
  const bool pack_on_gpu;
  const bool post_on_gpu;
  const bool pinned_buffer;
  const bool merge_partials;
  std::shared_ptr<const Oxs_MeshValue<OC_REAL8m>> cached_ms;
};

void Oxs_Demag::ComputeEnergyCuda(const Oxs_SimState& state,
                                 Oxs_ComputeEnergyData& oced) const
{
  // Applying demag may overwrite or free the previously published storage.
  if(cuda_share_spins) Oxs_CudaSpinScope::Invalidate();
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
          const Oxs_DemagTensor::A_coefs& a = A[(x*adimz+z)*adimy+y];
#else
          const Oxs_DemagTensor::A_coefs& a = A[(z*adimy+y)*adimx+x];
#endif
          tensor.push_back({scale*a.A00,scale*a.A01,scale*a.A02,
                            scale*a.A11,scale*a.A12,scale*a.A22});
        }
      }
    }
    cuda_demag = std::make_shared<Oxs_DemagCuda>(this,mesh,fft,tensor,size,
                                                   profile,cuda_pinned,cuda_host_threads,
                                                   cuda_pack_on_gpu,cuda_post_on_gpu,cuda_merge_partials);
  }
  cuda_demag->Compute(this,state,oced,
                      profile && benchmark_warmup == 0 ? &cuda_timing : nullptr,
                      cuda_share_spins,cuda_sum_outputs,cuda_direct_spin_upload,
                      static_cast<size_t>(cuda_registered_spin_mib)*1024*1024,
                      cuda_pack_sum_outputs);
}

#else

void Oxs_Demag::ComputeEnergyCuda(const Oxs_SimState&,
                                 Oxs_ComputeEnergyData&) const
{
  throw Oxs_ExtError(this,"This Oxs executable was built without CUDA support. Rebuild with make cuda-demag.");
}

#endif
