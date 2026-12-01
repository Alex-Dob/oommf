#include "rkf-cuda-api.h"

#include <cuda_runtime.h>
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

__global__ void Finish(size_t n, double3* error, const double3* derivatives,
                       Oxs_CudaRkfCoefficients weights)
{
  const size_t i = static_cast<size_t>(blockIdx.x)*blockDim.x+threadIdx.x;
  if(i<n) error[i] = Combine(derivatives,n,i,6,weights);
}
}

struct Oxs_CudaRkfWorkspace {
  size_t n = 0;
  double3* vectors = nullptr;
  double* material = nullptr;
  double* norms = nullptr;
  ~Oxs_CudaRkfWorkspace() {
    if(vectors) cudaFree(vectors);
    if(material) cudaFree(material);
    if(norms) cudaFree(norms);
  }
};

Oxs_CudaRkfWorkspace* Oxs_CudaRkfCreate(size_t n)
{
  std::unique_ptr<Oxs_CudaRkfWorkspace> work(new(std::nothrow) Oxs_CudaRkfWorkspace);
  if(!work || !n) return nullptr;
  work->n = n;
  if(cudaMalloc(&work->vectors,9*n*sizeof(double3))!=cudaSuccess
     || cudaMalloc(&work->material,3*n*sizeof(double))!=cudaSuccess
     || cudaMalloc(&work->norms,n*sizeof(double))!=cudaSuccess) return nullptr;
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
    && cudaMemcpy(w->vectors+2*n,derivative,n*sizeof(double3),cudaMemcpyHostToDevice)==cudaSuccess;
}

const void* Oxs_CudaRkfAdvance(Oxs_CudaRkfWorkspace* w, unsigned stage,
                              const double* torque, bool precess, double step,
                              Oxs_CudaRkfCoefficients coeff, Oxs_CudaRkfStaticField extra)
{
  const size_t n = w->n;
  Advance<<<(n+block_size-1)/block_size,block_size>>>(n,w->vectors,w->vectors+n,
      w->vectors+2*n,w->material,stage,torque,precess,step,coeff,extra,w->norms);
  return cudaGetLastError()==cudaSuccess ? w->vectors+n : nullptr;
}

bool Oxs_CudaRkfDownload(Oxs_CudaRkfWorkspace* w, Oxs_CudaRkfCoefficients weights,
                         void* spin, void* error, double* norms)
{
  const size_t n = w->n;
  Finish<<<(n+block_size-1)/block_size,block_size>>>(n,w->vectors+8*n,w->vectors+2*n,weights);
  return cudaGetLastError()==cudaSuccess
    && cudaMemcpy(spin,w->vectors+n,n*sizeof(double3),cudaMemcpyDeviceToHost)==cudaSuccess
    && cudaMemcpy(error,w->vectors+8*n,n*sizeof(double3),cudaMemcpyDeviceToHost)==cudaSuccess
    && cudaMemcpy(norms,w->norms,n*sizeof(double),cudaMemcpyDeviceToHost)==cudaSuccess;
}
