#include "flexomeenergy-cuda-api.h"
#include "flexomeenergy-cell.h"

#include <cuda_runtime.h>
#include <cstdio>
#include <memory>
#include <new>

namespace {
constexpr unsigned block_size = Oxs_CudaDemagOutput::BlockSize;
using Vector = double3;

bool Check(cudaError_t status, const char* action, char* error, size_t bytes)
{
  if(status == cudaSuccess) return true;
  std::snprintf(error,bytes,"%s: %s",action,cudaGetErrorString(status));
  return false;
}

template<class T>
cudaError_t Allocate(T*& p, size_t n)
{
  return cudaMalloc(reinterpret_cast<void**>(&p),n*sizeof(T));
}

// double3 has the interleaved layout of the host spin and electric-field arrays.
struct CellVector {
  double x, y, z;
  __host__ __device__ CellVector(double a, double b, double c) : x(a), y(b), z(c) {}
  __host__ __device__ CellVector operator-(CellVector v) const
  { return CellVector(x-v.x,y-v.y,z-v.z); }
  __host__ __device__ CellVector operator*(double a) const
  { return CellVector(x*a,y*a,z*a); }
};

struct CellView {
  const Vector* values;
  __host__ __device__ CellVector operator[](size_t i) const
  { const Vector v = values[i]; return CellVector(v.x,v.y,v.z); }
};

__device__ void ComputeCell(size_t i, CellView spins, CellView electric,
                            const double* ms, const double* inverse, FlexoMECudaGrid grid,
                            double& energy, CellVector& h, CellVector& torque)
{
  if(ms[i] == 0.0) return;
  const size_t nx = grid.dims.x, ny = grid.dims.y, nz = grid.dims.z;
  const size_t xy = nx*ny;
  const size_t x = i%nx, y = (i/nx)%ny, z = i/xy;
  const bool xm = x>0 && ms[i-1]!=0, xp = x+1<nx && ms[i+1]!=0;
  const bool ym = y>0 && ms[i-nx]!=0, yp = y+1<ny && ms[i+nx]!=0;
  const bool zm = z>0 && ms[i-xy]!=0, zp = z+1<nz && ms[i+xy]!=0;
  const CellVector m = spins[i];
  const CellVector normal(int(xm)-int(xp),int(ym)-int(yp),int(zm)-int(zp));
  FlexoMECell(m,electric[i],
              FlexoMEDifference<CellVector>(spins,i,size_t(1),xm,xp,grid.inv_dx),
              FlexoMEDifference<CellVector>(spins,i,nx,ym,yp,grid.inv_dy),
              FlexoMEDifference<CellVector>(spins,i,xy,zm,zp,grid.inv_dz),
              FlexoMEDifference<CellVector>(electric,i,size_t(1),xm,xp,grid.inv_dx),
              FlexoMEDifference<CellVector>(electric,i,nx,ym,yp,grid.inv_dy),
              FlexoMEDifference<CellVector>(electric,i,xy,zm,zp,grid.inv_dz),
              normal,grid.inv_dx,grid.inv_dy,grid.inv_dz,grid.b1,grid.b2,h,energy);
  h = h*(grid.field_factor*inverse[i]);
  torque = CellVector(m.y*h.z-m.z*h.y,m.z*h.x-m.x*h.z,m.x*h.y-m.y*h.x);
}

__device__ void StoreOutput(double* out, size_t index, double value, bool add)
{
  if(add) out[index] += value;
  else out[index] = value;
}

__global__ void FlexoKernel(CellView spins, CellView electric, const double* ms,
                           const double* inverse, double* out, double* block_sums,
                           bool add, size_t cells,
                           FlexoMECudaGrid grid, Oxs_CudaDemagOutput layout)
{
  __shared__ double sum[block_size];
  const size_t i = static_cast<size_t>(blockIdx.x)*blockDim.x+threadIdx.x;
  double energy = 0.0;
  if(i < cells) {
    CellVector h(0,0,0), torque(0,0,0);
    ComputeCell(i,spins,electric,ms,inverse,grid,energy,h,torque);
    if(layout.energy != Oxs_CudaDemagOutput::Absent) StoreOutput(out,layout.energy+i,energy,add);
    if(layout.field != Oxs_CudaDemagOutput::Absent) {
      StoreOutput(out,layout.field+i,h.x,add);
      StoreOutput(out,layout.field+cells+i,h.y,add);
      StoreOutput(out,layout.field+2*cells+i,h.z,add);
    }
    if(layout.torque != Oxs_CudaDemagOutput::Absent) {
      StoreOutput(out,layout.torque+i,torque.x,add);
      StoreOutput(out,layout.torque+cells+i,torque.y,add);
      StoreOutput(out,layout.torque+2*cells+i,torque.z,add);
    }
  }
  sum[threadIdx.x] = energy;
  for(unsigned stride=block_size/2; stride; stride/=2) {
    __syncthreads();
    if(threadIdx.x < stride) sum[threadIdx.x] += sum[threadIdx.x+stride];
  }
  if(threadIdx.x == 0) block_sums[blockIdx.x] = sum[0];
}
} // namespace

struct FlexoMECudaPlan {
  size_t cells = 0;
  int device = -1;
  Vector* spin = nullptr;
  Vector* electric = nullptr;
  double* ms = nullptr;
  double* inverse = nullptr;
  double* output = nullptr;
  double* host = nullptr;

  ~FlexoMECudaPlan()
  {
    if(spin) cudaFree(spin);
    if(electric) cudaFree(electric);
    if(ms) cudaFree(ms);
    if(inverse) cudaFree(inverse);
    if(output) cudaFree(output);
    if(host) cudaFreeHost(host);
  }
};

FlexoMECudaPlan* FlexoMECudaCreate(size_t n, const void* electric, char* error, size_t bytes)
{
  std::unique_ptr<FlexoMECudaPlan> p(new(std::nothrow) FlexoMECudaPlan);
  if(!p) {
    std::snprintf(error,bytes,"Unable to allocate FlexoMEEnergy CUDA plan");
    return nullptr;
  }
  p->cells = n;
  const Oxs_CudaDemagOutput full(n,true,true,true);
  if(!Check(cudaGetDevice(&p->device),"Selecting flexo CUDA device",error,bytes)
     || !Check(Allocate(p->electric,n),"Allocating electric field",error,bytes)
     || !Check(Allocate(p->ms,n),"Allocating flexo Ms",error,bytes)
     || !Check(Allocate(p->inverse,n),"Allocating inverse flexo Ms",error,bytes)
     || !Check(Allocate(p->output,full.count),"Allocating flexo outputs",error,bytes)
     || !Check(cudaMallocHost(reinterpret_cast<void**>(&p->host),full.count*sizeof(double)),
               "Allocating pinned flexo outputs",error,bytes)
     || !Check(cudaMemcpy(p->electric,electric,n*sizeof(Vector),cudaMemcpyHostToDevice),
               "Uploading electric field",error,bytes)) return nullptr;
  return p.release();
}

void FlexoMECudaDestroy(FlexoMECudaPlan* plan) { delete plan; }

bool FlexoMECudaSetMaterial(FlexoMECudaPlan* p, const void* ms, const void* inverse,
                           char* error, size_t bytes)
{
  const size_t n = p->cells*sizeof(double);
  return Check(cudaMemcpy(p->ms,ms,n,cudaMemcpyHostToDevice),"Uploading flexo Ms",error,bytes)
      && Check(cudaMemcpy(p->inverse,inverse,n,cudaMemcpyHostToDevice),
               "Uploading inverse flexo Ms",error,bytes);
}

const double* FlexoMECudaApply(FlexoMECudaPlan* p, const void* spin,
                              const void* shared_spin, int shared_device, bool& reused,
                              double* sum_output, double* merged_partials, bool& deferred,
                              FlexoMECudaGrid grid, Oxs_CudaDemagOutput layout,
                              char* error, size_t bytes)
{
  reused = shared_spin && shared_device == p->device;
  const Vector* gpu_spin = static_cast<const Vector*>(shared_spin);
  if(!reused) {
    if(!p->spin && !Check(Allocate(p->spin,p->cells),"Allocating flexo spins",error,bytes)) {
      return nullptr;
    }
    if(!Check(cudaMemcpy(p->spin,spin,p->cells*sizeof(Vector),cudaMemcpyHostToDevice),
              "Uploading flexo spins",error,bytes)) return nullptr;
    gpu_spin = p->spin;
  }
  deferred = reused && sum_output;
  double* out = deferred ? sum_output : p->output;
  FlexoKernel<<<layout.count-layout.partial,block_size>>>(
      CellView{gpu_spin},CellView{p->electric},p->ms,p->inverse,out,
      deferred && merged_partials ? merged_partials : p->output+layout.partial,
      deferred,p->cells,grid,layout);
  const size_t offset = deferred ? layout.partial : 0;
  if(!Check(cudaGetLastError(),"Computing flexomagnetoelectric energy",error,bytes)
     || (!(deferred && merged_partials) && !Check(cudaMemcpy(p->host+offset,p->output+offset,(layout.count-offset)*sizeof(double),cudaMemcpyDeviceToHost),
               "Downloading flexo outputs",error,bytes))) return nullptr;
  return p->host;
}
