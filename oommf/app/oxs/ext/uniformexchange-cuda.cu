#include "uniformexchange-cuda-api.h"

#include <cuda_runtime.h>

#include <cstdio>
#include <memory>
#include <new>

namespace {

constexpr unsigned block_size = Oxs_CudaDemagOutput::BlockSize;

bool Check(cudaError_t status, const char* action, char* error, size_t error_size)
{
  if(status == cudaSuccess) return true;
  std::snprintf(error,error_size,"%s: %s",action,cudaGetErrorString(status));
  return false;
}

template<class T>
cudaError_t Allocate(T*& ptr, size_t count)
{
  return cudaMalloc(reinterpret_cast<void**>(&ptr),count*sizeof(T));
}

__device__ void ExchangeCell(size_t i, const double* spin, const double* ms_inverse,
                             Oxs_CudaExchangeMesh mesh, double field_factor,
                             double& energy, double& maxdiff, double* field,
                             double* torque)
{
  if(ms_inverse[i] == 0.0) return;
  const size_t xy = static_cast<size_t>(mesh.dims.x)*mesh.dims.y;
  const int coordinate[] = {static_cast<int>(i % mesh.dims.x),
                            static_cast<int>((i / mesh.dims.x) % mesh.dims.y),
                            static_cast<int>(i / xy)};
  const int dimension[] = {mesh.dims.x,mesh.dims.y,mesh.dims.z};
  const size_t stride[] = {1,static_cast<size_t>(mesh.dims.x),xy};
  const double* m = spin+3*i;
  double sum[3] = {};
  for(int axis=0; axis<3; ++axis) {
    double differences[3] = {};
    for(int step=-1; step<=1; step+=2) {
      int neighbor = coordinate[axis]+step;
      if(neighbor == -1 || neighbor == dimension[axis]) {
        if(!mesh.periodic[axis]) continue;
        neighbor = neighbor < 0 ? dimension[axis]-1 : 0;
      }
      const int offset = neighbor-coordinate[axis];
      const size_t j = offset >= 0 ? i+static_cast<size_t>(offset)*stride[axis]
                                   : i-static_cast<size_t>(-offset)*stride[axis];
      if(ms_inverse[j] == 0.0) continue;
      const double* n = spin+3*j;
      const double dx=n[0]-m[0], dy=n[1]-m[1], dz=n[2]-m[2];
      differences[0] += dx;
      differences[1] += dy;
      differences[2] += dz;
      maxdiff = fmax(maxdiff,dx*dx+dy*dy+dz*dz);
    }
    for(int c=0;c<3;++c) sum[c] += mesh.weight[axis]*differences[c];
  }
  energy = m[0]*sum[0]+m[1]*sum[1]+m[2]*sum[2];
  const double factor = field_factor*ms_inverse[i];
  for(int c=0;c<3;++c) field[c] = factor*sum[c];
  torque[0] = m[1]*field[2]-m[2]*field[1];
  torque[1] = m[2]*field[0]-m[0]*field[2];
  torque[2] = m[0]*field[1]-m[1]*field[0];
}

__device__ void StoreOutput(double* out, size_t index, double value, bool add)
{
  if(add) out[index] += value;
  else out[index] = value;
}

__global__ void ExchangeKernel(const double* spin, const double* ms_inverse,
                                double* out, double* block_sums, bool add,
                                size_t cells, Oxs_CudaExchangeMesh mesh,
                                double field_factor, Oxs_CudaDemagOutput layout)
{
  __shared__ double energy_sum[block_size];
  __shared__ double max_spin_diff[block_size];
  const size_t i = static_cast<size_t>(blockIdx.x)*blockDim.x+threadIdx.x;
  double energy = 0.0, maxdiff = 0.0;
  if(i < cells) {
    double field[3] = {}, torque[3] = {};
    ExchangeCell(i,spin,ms_inverse,mesh,field_factor,energy,maxdiff,field,torque);
    if(layout.energy != Oxs_CudaDemagOutput::Absent) StoreOutput(out,layout.energy+i,energy,add);
    for(int c=0;c<3;++c) {
      if(layout.field != Oxs_CudaDemagOutput::Absent) StoreOutput(out,layout.field+c*cells+i,field[c],add);
      if(layout.torque != Oxs_CudaDemagOutput::Absent) StoreOutput(out,layout.torque+c*cells+i,torque[c],add);
    }
  }
  energy_sum[threadIdx.x] = energy;
  max_spin_diff[threadIdx.x] = maxdiff;
  for(unsigned stride=block_size/2; stride; stride/=2) {
    __syncthreads();
    if(threadIdx.x < stride) {
      energy_sum[threadIdx.x] += energy_sum[threadIdx.x+stride];
      max_spin_diff[threadIdx.x] = fmax(max_spin_diff[threadIdx.x],max_spin_diff[threadIdx.x+stride]);
    }
  }
  if(threadIdx.x == 0) {
    block_sums[blockIdx.x] = energy_sum[0];
    block_sums[gridDim.x+blockIdx.x] = max_spin_diff[0];
  }
}

} // namespace

struct Oxs_CudaExchangePlan {
  size_t cells = 0;
  int device = -1;
  size_t blocks = 0;
  double* spin = nullptr;
  double* ms_inverse = nullptr;
  double* output = nullptr;
  double* host_output = nullptr;

  ~Oxs_CudaExchangePlan()
  {
    if(spin) cudaFree(spin);
    if(ms_inverse) cudaFree(ms_inverse);
    if(output) cudaFree(output);
    if(host_output) cudaFreeHost(host_output);
  }
};

Oxs_CudaExchangePlan* Oxs_CudaExchangeCreate(size_t cells, char* error, size_t error_size)
{
  std::unique_ptr<Oxs_CudaExchangePlan> p(new(std::nothrow) Oxs_CudaExchangePlan);
  if(!p) {
    std::snprintf(error,error_size,"Unable to allocate exchange plan");
    return nullptr;
  }
  p->cells = cells;
  const Oxs_CudaDemagOutput full(cells,true,true,true);
  p->blocks = full.count-full.partial;
  const size_t output_values = full.count+p->blocks;
  if(!Check(cudaGetDevice(&p->device),"Selecting exchange CUDA device",error,error_size)
     || !Check(Allocate(p->ms_inverse,cells),"Allocating inverse Ms",error,error_size)
     || !Check(Allocate(p->output,output_values),"Allocating exchange outputs",error,error_size)
     || !Check(cudaMallocHost(reinterpret_cast<void**>(&p->host_output),
                             output_values*sizeof(double)),
               "Allocating exchange host outputs",error,error_size)) return nullptr;
  return p.release();
}

void Oxs_CudaExchangeDestroy(Oxs_CudaExchangePlan* plan)
{
  delete plan;
}

bool Oxs_CudaExchangeSetMsInverse(Oxs_CudaExchangePlan* plan, const void* values,
                                 char* error, size_t error_size)
{
  return Check(cudaMemcpy(plan->ms_inverse,values,plan->cells*sizeof(double),
                          cudaMemcpyHostToDevice),"Uploading inverse Ms",error,error_size);
}

const double* Oxs_CudaExchangeApply(Oxs_CudaExchangePlan* plan, const void* spin,
                                   const void* shared_spin, int shared_device, bool& reused,
                              double* sum_output, double* merged_partials, bool& deferred,
                                   Oxs_CudaExchangeMesh mesh, double field_factor,
                                   Oxs_CudaDemagOutput layout, char* error, size_t error_size)
{
  reused = shared_spin && shared_device == plan->device;
  const double* device_spin = static_cast<const double*>(shared_spin);
  if(!reused) {
    if(!plan->spin && !Check(Allocate(plan->spin,3*plan->cells),
                             "Allocating exchange spins",error,error_size)) return nullptr;
    if(!Check(cudaMemcpy(plan->spin,spin,3*plan->cells*sizeof(double),cudaMemcpyHostToDevice),
              "Uploading exchange spins",error,error_size)) return nullptr;
    device_spin = plan->spin;
  }
  deferred = reused && sum_output;
  double* out = deferred ? sum_output : plan->output;
  ExchangeKernel<<<plan->blocks,block_size>>>(device_spin,plan->ms_inverse,out,
      deferred && merged_partials ? merged_partials : plan->output+layout.partial,
      deferred,plan->cells,mesh,field_factor,layout);
  const size_t offset = deferred ? layout.partial : 0;
  if(!Check(cudaGetLastError(),"Computing six-neighbor exchange",error,error_size)
     || (!(deferred && merged_partials) && !Check(cudaMemcpy(plan->host_output+offset,plan->output+offset,
                          (layout.count+plan->blocks-offset)*sizeof(double),cudaMemcpyDeviceToHost),
               "Downloading exchange outputs",error,error_size))) return nullptr;
  return plan->host_output;
}
