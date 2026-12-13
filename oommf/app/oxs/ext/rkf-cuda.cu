#include "rkf-cuda-api.h"

#include <cuda_runtime.h>
#include <algorithm>
#include <cfloat>
#include <cstring>
#include <memory>
#include <new>
#include <atomic>
#include <vector>

namespace {
constexpr unsigned block_size = 256;

__device__ double Normalize(double3& spin)
{
  double error = 1.0-spin.x*spin.x;
  error -= spin.y*spin.y;
  error -= spin.z*spin.z;
  const double norm = 1.0-error;
  if(!(norm > 0.0) || !isfinite(norm)) return -1.0;
  if(fabs(error)>6.055454452393343e-6) {
    const double inv = 1.0/sqrt(norm);
    spin.x *= inv;
    spin.y *= inv;
    spin.z *= inv;
    error = 1.0-spin.x*spin.x;
    error -= spin.y*spin.y;
    error -= spin.z*spin.z;
  }
  if(fabs(error)>4.440892098500626e-16) {
    const double adj = ((0.3125*error+0.375)*error+0.5)*error;
    spin.x += adj*spin.x;
    spin.y += adj*spin.y;
    spin.z += adj*spin.z;
  }
  return norm;
}

__device__ double3 Combine(const double3* derivatives, size_t n, size_t i,
                          unsigned count, Oxs_CudaRkfCoefficients coeff)
{
  double3 out = {};
  for(unsigned j=0;j<count;++j) {
    if(coeff.weights[j]==0.0) continue;
    const auto d = derivatives[j*n+i];
    out.x += coeff.weights[j]*d.x;
    out.y += coeff.weights[j]*d.y;
    out.z += coeff.weights[j]*d.z;
  }
  return out;
}

__device__ double3 TotalTorque(size_t n, size_t i, double3 m, double ms,
                               const double* torque, Oxs_CudaRkfStaticField extra)
{
  const double scale = (extra.anisotropy/ms)
    *(m.x*extra.axis[0]+m.y*extra.axis[1]+m.z*extra.axis[2]);
  const double hx = extra.field[0]+scale*extra.axis[0];
  const double hy = extra.field[1]+scale*extra.axis[1];
  const double hz = extra.field[2]+scale*extra.axis[2];
  return {torque[i]+(m.y*hz-m.z*hy),torque[n+i]+(m.z*hx-m.x*hz),
          torque[2*n+i]+(m.x*hy-m.y*hx)};
}

__device__ double3 Derivative(double3 m, double3 torque, double alpha,
                              double gamma, bool precess)
{
  const double p = precess ? 1.0 : 0.0;
  return {gamma*(p*torque.x+alpha*(m.y*torque.z-m.z*torque.y)),
          gamma*(p*torque.y+alpha*(m.z*torque.x-m.x*torque.z)),
          gamma*(p*torque.z+alpha*(m.x*torque.y-m.y*torque.x))};
}

__device__ double MagSq(double3 v)
{
  return v.x*v.x+v.y*v.y+v.z*v.z;
}

__global__ void Advance(size_t n, const double3* initial, double3* spin,
                        double3* derivatives, const double* material,
                        unsigned stage, const double* torque, bool precess,
                        double step, Oxs_CudaRkfCoefficients coeff, Oxs_CudaRkfStaticField extra,
                        double* norms)
{
  const size_t i = static_cast<size_t>(blockIdx.x)*blockDim.x+threadIdx.x;
  if(i>=n) return;
  if(stage) {
    double3 d = {};
    if(material[i]!=0.0) {
      const auto m = spin[i];
      d = Derivative(m,TotalTorque(n,i,m,material[i],torque,extra),
                     material[n+i],material[2*n+i],precess);
    }
    derivatives[stage*n+i] = d;
  }
  const auto initial_spin = initial[i];
  const auto d = Combine(derivatives,n,i,stage+1,coeff);
  double3 next = {initial_spin.x+step*d.x,initial_spin.y+step*d.y,initial_spin.z+step*d.z};
  // Keep the input valid until the caller can fall back to the CPU path.
  const double norm = Normalize(next);
  if(norm<0.0) {
    next = initial_spin;
  }
  if(norms[i]>=0.0) norms[i] = norm;
  spin[i] = next;
}

__device__ double2 NormSpan(double2 span, double2 other)
{
  return make_double2(fmin(span.x,other.x),fmax(span.y,other.y));
}

__device__ double2 ReduceNormSpan(double2 span)
{
  __shared__ double2 work[block_size];
  work[threadIdx.x] = span;
  for(unsigned stride=block_size/2;stride;stride/=2) {
    __syncthreads();
    if(threadIdx.x<stride) work[threadIdx.x] = NormSpan(work[threadIdx.x],work[threadIdx.x+stride]);
  }
  __syncthreads();
  return work[0];
}

__global__ void ReduceBlockNorms(size_t n, const double* norms, double2* block_spans)
{
  const size_t i = static_cast<size_t>(blockIdx.x)*blockDim.x+threadIdx.x;
  double2 span = i<n ? make_double2(norms[i],norms[i]) : make_double2(DBL_MAX,0.0);
  span = ReduceNormSpan(span);
  if(threadIdx.x==0) block_spans[blockIdx.x] = span;
}

__global__ void BuildErrorVector(size_t n, double3* error, const double3* derivatives,
                                 Oxs_CudaRkfCoefficients weights)
{
  const size_t i = static_cast<size_t>(blockIdx.x)*blockDim.x+threadIdx.x;
  if(i<n) error[i] = Combine(derivatives,n,i,6,weights);
}

__global__ void FinishNormSpan(size_t blocks, const double2* spans, double* output)
{
  double2 span = make_double2(DBL_MAX,0.0);
  for(size_t i=threadIdx.x;i<blocks;i+=blockDim.x) span = NormSpan(span,spans[i]);
  span = ReduceNormSpan(span);
  if(threadIdx.x==0) {
    output[0] = span.x;
    output[1] = span.y;
  }
}
__device__ void Merge(Oxs_CudaRkfDiagnostics& a, const Oxs_CudaRkfDiagnostics& b)
{
  a.max_error_sq = fmax(a.max_error_sq,b.max_error_sq);
  a.max_derivative_sq = fmax(a.max_derivative_sq,b.max_derivative_sq);
  a.dissipation += b.dissipation;
  a.energy_delta += b.energy_delta;
  a.energy_variance += b.energy_variance;
  a.initial_energy += b.initial_energy;
  a.candidate_energy += b.candidate_energy;
  a.min_norm_sq = fmin(a.min_norm_sq,b.min_norm_sq);
  a.max_norm_sq = fmax(a.max_norm_sq,b.max_norm_sq);
  a.max_spin_delta_sq = fmax(a.max_spin_delta_sq,b.max_spin_delta_sq);
  for(unsigned k=0;k<3;++k) {
    a.magnetization[k] += b.magnetization[k];
    a.magnetization_rate[k] += b.magnetization_rate[k];
  }
}

__device__ void ReduceDiagnostics(Oxs_CudaRkfDiagnostics value,
                                   Oxs_CudaRkfDiagnostics* output)
{
  __shared__ Oxs_CudaRkfDiagnostics work[block_size];
  work[threadIdx.x] = value;
  for(unsigned stride=block_size/2;stride;stride/=2) {
    __syncthreads();
    if(threadIdx.x<stride) Merge(work[threadIdx.x],work[threadIdx.x+stride]);
  }
  if(threadIdx.x==0) *output = work[0];
}

__global__ void EvaluateEndpoint(size_t n, const double3* spin, const double* material,
                                  const double* torque, bool precess, double volume,
                                  Oxs_CudaRkfStaticField extra, const double3* derivatives,
                                  Oxs_CudaRkfCoefficients weights, double endpoint_weight,
                                  double3* derivative, Oxs_CudaRkfDiagnostics* blocks,
                                  const double* density, const double* accepted_energy,
                                  double* candidate_energy, double mu0,
                                  const double* norms, const double3* initial)
{
  const size_t i = static_cast<size_t>(blockIdx.x)*blockDim.x+threadIdx.x;
  Oxs_CudaRkfDiagnostics value = {};
  value.min_norm_sq = DBL_MAX;
  if(i<n) {
    value.min_norm_sq = value.max_norm_sq = norms[i];
    const double ms = material[i];
    const auto m = spin[i];
    const auto original = initial[i];
    value.max_spin_delta_sq = MagSq({m.x-original.x,m.y-original.y,m.z-original.z});
    double3 d = {};
    if(ms!=0.0) {
      const auto t = TotalTorque(n,i,m,ms,torque,extra);
      const double a = material[n+i], g = material[2*n+i];
      const double torque_sq = MagSq(t);
      d = Derivative(m,t,a,g,precess);
      value.max_derivative_sq = ((precess ? 1.0 : 0.0)+a*a)*torque_sq*g*g;
      value.dissipation = -torque_sq*ms*volume*a*g;
    }
    if(density) {
      double candidate = density[i];
      if(ms!=0.0) {
        const double k1 = 0.5*mu0*extra.anisotropy;
        const double dot = m.x*extra.axis[0]+m.y*extra.axis[1]+m.z*extra.axis[2];
        const double3 cross = {m.y*extra.axis[2]-m.z*extra.axis[1],
                              m.z*extra.axis[0]-m.x*extra.axis[2],
                              m.x*extra.axis[1]-m.y*extra.axis[0]};
        candidate += k1>0.0 ? k1*MagSq(cross) : -k1*dot*dot;
        candidate -= mu0*ms*(m.x*extra.field[0]+m.y*extra.field[1]+m.z*extra.field[2]);
      }
      candidate_energy[i] = candidate;
      const double accepted = accepted_energy[i];
      value.energy_delta = candidate-accepted;
      value.energy_variance = candidate*candidate+accepted*accepted;
      value.initial_energy = accepted;
      value.candidate_energy = candidate;
    }
    derivative[i] = d;
    auto error = Combine(derivatives,n,i,6,weights);
    error.x += endpoint_weight*d.x;
    error.y += endpoint_weight*d.y;
    error.z += endpoint_weight*d.z;
    value.max_error_sq = MagSq(error);
    value.magnetization[0] = ms*m.x;
    value.magnetization[1] = ms*m.y;
    value.magnetization[2] = ms*m.z;
    value.magnetization_rate[0] = ms*d.x;
    value.magnetization_rate[1] = ms*d.y;
    value.magnetization_rate[2] = ms*d.z;
  }
  ReduceDiagnostics(value,blocks+blockIdx.x);
}

__global__ void FinishDiagnostics(size_t count, const Oxs_CudaRkfDiagnostics* blocks,
                                   Oxs_CudaRkfDiagnostics* output)
{
  Oxs_CudaRkfDiagnostics value = {};
  value.min_norm_sq = DBL_MAX;
  for(size_t i=threadIdx.x;i<count;i+=blockDim.x) Merge(value,blocks[i]);
  ReduceDiagnostics(value,output);
}

}

// Shared with published states, which may outlive the evolver. Only the
// integrator mutates the pool. Readers release their reference after D2H.
struct Oxs_CudaRkfSpin {
  double* values = nullptr;
  size_t bytes = 0;
  int device = 0;
  mutable std::atomic<unsigned long long> downloads{0};
  ~Oxs_CudaRkfSpin() { if(values) cudaFree(values); }
};

struct Oxs_CudaRkfWorkspace {
  size_t n = 0;
  size_t blocks = 0;
  double3* vectors = nullptr;  // Initial spin, then six derivatives.
  std::vector<std::shared_ptr<Oxs_CudaRkfSpin>> spins;
  size_t active = 0;
  unsigned long long retained = 0;
  double3* derivative = nullptr;
  Oxs_CudaRkfDiagnostics* diagnostic_blocks = nullptr;
  double* norms = nullptr;
  double* accepted_energy = nullptr;
  double* candidate_energy = nullptr;
  double2* block_spans = nullptr;
  double* material = nullptr;
  void* pinned_endpoint = nullptr;
  std::unique_ptr<double[]> pageable_endpoint;

  size_t SpinBytes() const { return n*sizeof(double3)+2*sizeof(double); }
  size_t DerivativeBytes() const { return n*sizeof(double3)+sizeof(Oxs_CudaRkfDiagnostics); }
  bool SelectWritableSpin() {
    for(size_t i=0;i<spins.size();++i) {
      if(spins[i].use_count()==1) {
        active = i;
        return true;
      }
    }
    auto slot = std::make_shared<Oxs_CudaRkfSpin>();
    slot->bytes = n*sizeof(double3);
    if(cudaGetDevice(&slot->device)!=cudaSuccess
       || cudaMalloc(&slot->values,SpinBytes())!=cudaSuccess) return false;
    spins.push_back(slot);
    active = spins.size()-1;
    return true;
  }
  double3* Spins() const { return reinterpret_cast<double3*>(spins[active]->values); }
  double* NormSpan() const { return spins[active]->values+3*n; }
  double3* DerivativeBuffer() const { return derivative; }
  Oxs_CudaRkfDiagnostics* Diagnostics() const {
    return reinterpret_cast<Oxs_CudaRkfDiagnostics*>(DerivativeBuffer()+n);
  }
  void* Host() const { return pinned_endpoint ? pinned_endpoint : pageable_endpoint.get(); }

  ~Oxs_CudaRkfWorkspace() {
    if(vectors) cudaFree(vectors);
    if(derivative) cudaFree(derivative);
    if(material) cudaFree(material);
    if(norms) cudaFree(norms);
    if(accepted_energy) cudaFree(accepted_energy);
    if(candidate_energy) cudaFree(candidate_energy);
    if(block_spans) cudaFree(block_spans);
    if(diagnostic_blocks) cudaFree(diagnostic_blocks);
    if(pinned_endpoint) cudaFreeHost(pinned_endpoint);
  }
};

Oxs_CudaRkfWorkspace* Oxs_CudaRkfCreate(size_t n)
{
  std::unique_ptr<Oxs_CudaRkfWorkspace> work(new(std::nothrow) Oxs_CudaRkfWorkspace);
  if(!work || !n) return nullptr;
  work->n = n;
  work->blocks = (n+block_size-1)/block_size;
  if(cudaMalloc(&work->vectors,7*n*sizeof(double3))!=cudaSuccess
     || !work->SelectWritableSpin()
     || cudaMalloc(&work->derivative,work->DerivativeBytes())!=cudaSuccess
     || cudaMalloc(&work->material,3*n*sizeof(double))!=cudaSuccess
     || cudaMalloc(&work->norms,n*sizeof(double))!=cudaSuccess
     || cudaMalloc(&work->accepted_energy,n*sizeof(double))!=cudaSuccess
     || cudaMalloc(&work->candidate_energy,n*sizeof(double))!=cudaSuccess
     || cudaMalloc(&work->block_spans,work->blocks*sizeof(double2))!=cudaSuccess
     || cudaMalloc(&work->diagnostic_blocks,work->blocks*sizeof(Oxs_CudaRkfDiagnostics))!=cudaSuccess) return nullptr;
  const size_t host_bytes = std::max(work->SpinBytes(),sizeof(Oxs_CudaRkfDiagnostics));
  if(cudaMallocHost(&work->pinned_endpoint,host_bytes)!=cudaSuccess) {
    cudaGetLastError();
    work->pageable_endpoint.reset(new(std::nothrow) double[host_bytes/sizeof(double)]);
    if(!work->pageable_endpoint) return nullptr;
  }
  return work.release();
}

void Oxs_CudaRkfDestroy(Oxs_CudaRkfWorkspace* work) { delete work; }

bool Oxs_CudaRkfSetMaterial(Oxs_CudaRkfWorkspace* w, const double* ms,
                            const double* alpha, const double* gamma)
{
  const size_t n = w->n;
  return cudaMemcpy(w->material,ms,n*sizeof(double),cudaMemcpyHostToDevice)==cudaSuccess
    && cudaMemcpy(w->material+n,alpha,n*sizeof(double),cudaMemcpyHostToDevice)==cudaSuccess
    && cudaMemcpy(w->material+2*n,gamma,n*sizeof(double),cudaMemcpyHostToDevice)==cudaSuccess;
}

bool Oxs_CudaRkfStart(Oxs_CudaRkfWorkspace* w, Oxs_CudaRkfInput source,
                      const void* spin, const void* derivative)
{
  const size_t n = w->n;
  if(cudaMemset(w->norms,0,n*sizeof(double))!=cudaSuccess) return false;
  if(source==Oxs_CudaRkfInput::Retry) return w->SelectWritableSpin();
  const size_t bytes = n*sizeof(double3);
  if(source==Oxs_CudaRkfInput::Endpoint) {
    // Queue the old endpoint as input before selecting new stage storage.
    return cudaMemcpyAsync(w->vectors,w->Spins(),bytes,cudaMemcpyDeviceToDevice)==cudaSuccess
      && cudaMemcpyAsync(w->vectors+n,w->DerivativeBuffer(),bytes,cudaMemcpyDeviceToDevice)==cudaSuccess
      && w->SelectWritableSpin();
  }
  return w->SelectWritableSpin()
    && cudaMemcpy(w->vectors,spin,bytes,cudaMemcpyHostToDevice)==cudaSuccess
    && cudaMemcpy(w->vectors+n,derivative,bytes,cudaMemcpyHostToDevice)==cudaSuccess;
}

const void* Oxs_CudaRkfAdvance(Oxs_CudaRkfWorkspace* w, unsigned stage,
                              const double* torque, bool precess, double step,
                              Oxs_CudaRkfCoefficients coeff, Oxs_CudaRkfStaticField extra)
{
  const size_t n = w->n;
  Advance<<<w->blocks,block_size>>>(n,w->vectors,w->Spins(),
      w->vectors+n,w->material,stage,torque,precess,step,coeff,extra,w->norms);
  return cudaGetLastError()==cudaSuccess ? w->Spins() : nullptr;
}

bool Oxs_CudaRkfDownloadSpin(Oxs_CudaRkfWorkspace* w, void* spin, double* norm_span)
{
  ReduceBlockNorms<<<w->blocks,block_size>>>(w->n,w->norms,w->block_spans);
  if(cudaGetLastError()!=cudaSuccess) return false;
  FinishNormSpan<<<1,block_size>>>(w->blocks,w->block_spans,w->NormSpan());
  if(cudaGetLastError()!=cudaSuccess
     || cudaMemcpy(w->Host(),w->Spins(),w->SpinBytes(),cudaMemcpyDeviceToHost)!=cudaSuccess) return false;
  const auto* bytes = static_cast<const char*>(w->Host());
  const size_t vector_bytes = w->n*sizeof(double3);
  std::memcpy(spin,bytes,vector_bytes);
  std::memcpy(norm_span,bytes+vector_bytes,2*sizeof(double));
  return true;
}

std::shared_ptr<const Oxs_CudaRkfSpin> Oxs_CudaRkfRetainSpin(Oxs_CudaRkfWorkspace* w)
{
  // DownloadDiagnostics has already synchronized the endpoint kernels.
  ++w->retained;
  return w->spins[w->active];
}

bool Oxs_CudaRkfDownloadAcceptedSpin(const Oxs_CudaRkfSpin& slot, void* spin)
{
  // A background checkpoint may run on a different host thread.
  int previous;
  if(cudaGetDevice(&previous)!=cudaSuccess) return false;
  if(previous!=slot.device && cudaSetDevice(slot.device)!=cudaSuccess) return false;
  const auto status = cudaMemcpy(spin,slot.values,slot.bytes,cudaMemcpyDeviceToHost);
  if(previous!=slot.device && cudaSetDevice(previous)!=cudaSuccess) return false;
  if(status!=cudaSuccess) return false;
  ++slot.downloads;
  return true;
}

void Oxs_CudaRkfSpinCounts(const Oxs_CudaRkfWorkspace* w,unsigned long long& retained,
                           unsigned long long& downloaded)
{
  retained = w->retained;
  downloaded = 0;
  for(const auto& slot : w->spins) downloaded += slot->downloads.load();
}

bool Oxs_CudaRkfFinish(Oxs_CudaRkfWorkspace* w, const double* torque, const double* density,
                       bool precess, double volume, double mu0, Oxs_CudaRkfStaticField extra,
                       Oxs_CudaRkfCoefficients weights, double endpoint_weight)
{
  EvaluateEndpoint<<<w->blocks,block_size>>>(w->n,w->Spins(),w->material,torque,
      precess,volume,extra,w->vectors+w->n,weights,endpoint_weight,
      w->DerivativeBuffer(),w->diagnostic_blocks,density,w->accepted_energy,w->candidate_energy,
      mu0,w->norms,w->vectors);
  if(cudaGetLastError()!=cudaSuccess) return false;
  FinishDiagnostics<<<1,block_size>>>(w->blocks,w->diagnostic_blocks,w->Diagnostics());
  return cudaGetLastError()==cudaSuccess;
}

bool Oxs_CudaRkfDownloadDiagnostics(Oxs_CudaRkfWorkspace* w, Oxs_CudaRkfDiagnostics& summary)
{
  if(cudaMemcpy(w->Host(),w->Diagnostics(),sizeof(summary),cudaMemcpyDeviceToHost)!=cudaSuccess) {
    return false;
  }
  std::memcpy(&summary,w->Host(),sizeof(summary));
  return true;
}

bool Oxs_CudaRkfDownloadDerivative(Oxs_CudaRkfWorkspace* w, bool endpoint, void* derivative)
{
  const auto* source = endpoint ? w->DerivativeBuffer() : w->vectors+w->n;
  return cudaMemcpy(derivative,source,w->n*sizeof(double3),cudaMemcpyDeviceToHost)==cudaSuccess;
}

bool Oxs_CudaRkfDownloadError(Oxs_CudaRkfWorkspace* w, Oxs_CudaRkfCoefficients weights, void* error)
{
  BuildErrorVector<<<w->blocks,block_size>>>(w->n,w->DerivativeBuffer(),w->vectors+w->n,weights);
  return cudaGetLastError()==cudaSuccess
    && cudaMemcpy(error,w->DerivativeBuffer(),w->n*sizeof(double3),cudaMemcpyDeviceToHost)==cudaSuccess;
}

bool Oxs_CudaRkfSetEnergy(Oxs_CudaRkfWorkspace* w, const double* energy)
{
  return cudaMemcpy(w->accepted_energy,energy,w->n*sizeof(double),cudaMemcpyHostToDevice)==cudaSuccess;
}

bool Oxs_CudaRkfGetEnergy(Oxs_CudaRkfWorkspace* w, double* energy)
{
  return cudaMemcpy(energy,w->accepted_energy,w->n*sizeof(double),cudaMemcpyDeviceToHost)==cudaSuccess;
}

void Oxs_CudaRkfAcceptEnergy(Oxs_CudaRkfWorkspace* w)
{
  std::swap(w->accepted_energy,w->candidate_energy);
}
