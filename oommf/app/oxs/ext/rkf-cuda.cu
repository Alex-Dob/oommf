#include "rkf-cuda-api.h"

#include <cuda_runtime.h>
#include <cfloat>
#include <cstring>
#include <memory>
#include <new>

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
      const double scale = (extra.anisotropy/material[i])
        *(m.x*extra.axis[0]+m.y*extra.axis[1]+m.z*extra.axis[2]);
      const double hx = extra.field[0]+scale*extra.axis[0];
      const double hy = extra.field[1]+scale*extra.axis[1];
      const double hz = extra.field[2]+scale*extra.axis[2];
      const double tx = torque[i] + m.y*hz-m.z*hy;
      const double ty = torque[n+i] + m.z*hx-m.x*hz;
      const double tz = torque[2*n+i] + m.x*hy-m.y*hx;
      const double alpha=material[n+i], gamma=material[2*n+i];
      d.x = gamma*((precess ? tx : 0.0)+alpha*(m.y*tz-m.z*ty));
      d.y = gamma*((precess ? ty : 0.0)+alpha*(m.z*tx-m.x*tz));
      d.z = gamma*((precess ? tz : 0.0)+alpha*(m.x*ty-m.y*tx));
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

__global__ void Finish(size_t n, double3* error, const double3* derivatives,
                       Oxs_CudaRkfCoefficients weights, const double* norms,
                       double2* block_spans)
{
  const size_t i = static_cast<size_t>(blockIdx.x)*blockDim.x+threadIdx.x;
  double2 span = make_double2(DBL_MAX,0.0);
  if(i<n) {
    error[i] = Combine(derivatives,n,i,6,weights);
    span = make_double2(norms[i],norms[i]);
  }
  span = ReduceNormSpan(span);
  if(threadIdx.x==0) block_spans[blockIdx.x] = span;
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
}

struct Oxs_CudaRkfWorkspace {
  size_t n = 0;
  size_t blocks = 0;
  double3* vectors = nullptr;  // Initial spin, then six derivatives.
  double3* endpoint = nullptr; // Spin and error vectors, then two doubles.
  double* norms = nullptr;
  double2* block_spans = nullptr;
  double* material = nullptr;
  void* pinned_endpoint = nullptr;
  std::unique_ptr<double[]> pageable_endpoint;

  size_t EndpointBytes() const { return 2*n*sizeof(double3)+2*sizeof(double); }

  ~Oxs_CudaRkfWorkspace() {
    if(vectors) cudaFree(vectors);
    if(endpoint) cudaFree(endpoint);
    if(material) cudaFree(material);
    if(norms) cudaFree(norms);
    if(block_spans) cudaFree(block_spans);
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
     || cudaMalloc(&work->endpoint,work->EndpointBytes())!=cudaSuccess
     || cudaMalloc(&work->material,3*n*sizeof(double))!=cudaSuccess
     || cudaMalloc(&work->norms,n*sizeof(double))!=cudaSuccess
     || cudaMalloc(&work->block_spans,work->blocks*sizeof(double2))!=cudaSuccess) return nullptr;
  if(cudaMallocHost(&work->pinned_endpoint,work->EndpointBytes())!=cudaSuccess) {
    cudaGetLastError();
    work->pageable_endpoint.reset(new(std::nothrow) double[work->EndpointBytes()/sizeof(double)]);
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

bool Oxs_CudaRkfStart(Oxs_CudaRkfWorkspace* w, const void* spin, const void* derivative)
{
  const size_t n = w->n;
  return cudaMemset(w->norms,0,n*sizeof(double))==cudaSuccess
    && cudaMemcpy(w->vectors,spin,n*sizeof(double3),cudaMemcpyHostToDevice)==cudaSuccess
    && cudaMemcpy(w->vectors+n,derivative,n*sizeof(double3),cudaMemcpyHostToDevice)==cudaSuccess;
}

const void* Oxs_CudaRkfAdvance(Oxs_CudaRkfWorkspace* w, unsigned stage,
                              const double* torque, bool precess, double step,
                              Oxs_CudaRkfCoefficients coeff, Oxs_CudaRkfStaticField extra)
{
  const size_t n = w->n;
  Advance<<<w->blocks,block_size>>>(n,w->vectors,w->endpoint,
      w->vectors+n,w->material,stage,torque,precess,step,coeff,extra,w->norms);
  return cudaGetLastError()==cudaSuccess ? w->endpoint : nullptr;
}

bool Oxs_CudaRkfDownload(Oxs_CudaRkfWorkspace* w, Oxs_CudaRkfCoefficients weights,
                         void* spin, void* error, double* norm_span)
{
  const size_t n = w->n;
  Finish<<<w->blocks,block_size>>>(n,w->endpoint+n,w->vectors+n,weights,w->norms,w->block_spans);
  if(cudaGetLastError()!=cudaSuccess) return false;
  FinishNormSpan<<<1,block_size>>>(w->blocks,w->block_spans,
                                    reinterpret_cast<double*>(w->endpoint+2*n));
  if(cudaGetLastError()!=cudaSuccess) return false;

  void* buffer = w->pinned_endpoint ? w->pinned_endpoint : w->pageable_endpoint.get();
  if(cudaMemcpy(buffer,w->endpoint,w->EndpointBytes(),cudaMemcpyDeviceToHost)!=cudaSuccess) {
    return false;
  }
  const auto* bytes = static_cast<const char*>(buffer);
  const size_t vector_bytes = n*sizeof(double3);
  std::memcpy(spin,bytes,vector_bytes);
  std::memcpy(error,bytes+vector_bytes,vector_bytes);
  std::memcpy(norm_span,bytes+2*vector_bytes,2*sizeof(double));
  return true;
}
