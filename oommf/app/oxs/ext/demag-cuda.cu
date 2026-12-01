#include "demag-cuda-api.h"

#include <cuda_runtime.h>
#include <cufft.h>

#include <climits>
#include <cstdio>
#include <memory>
#include <new>

namespace {

constexpr int block_size = Oxs_CudaDemagOutput::BlockSize;

size_t CellCount(Oxs_CudaDemagGrid grid)
{
  return static_cast<size_t>(grid.x) * grid.y * grid.z;
}

bool FitsPlan(Oxs_CudaDemagGrid grid)
{
  // cuFFT's batched interface takes int distances between planes.
  return grid.x > 0 && grid.y > 0 && grid.z > 0
      && INT_MAX / grid.x / grid.y >= grid.z;
}

template <typename T>
cudaError_t Allocate(T*& ptr, size_t count)
{
  return cudaMalloc(reinterpret_cast<void**>(&ptr), count * sizeof(T));
}

bool Check(cudaError_t status, const char* action, char* error,
           size_t error_size)
{
  if(status == cudaSuccess) return true;
  std::snprintf(error, error_size, "%s: %s", action,
                cudaGetErrorString(status));
  return false;
}

bool Check(cufftResult status, const char* action, char* error,
           size_t error_size)
{
  if(status == CUFFT_SUCCESS) return true;
  std::snprintf(error, error_size, "%s: cuFFT error %d", action,
                static_cast<int>(status));
  return false;
}

__device__ size_t PaddedIndex(size_t i, Oxs_CudaDemagGrid mesh,
                              Oxs_CudaDemagGrid fft)
{
  const size_t x = i % mesh.x;
  const size_t y = (i / mesh.x) % mesh.y;
  const size_t z = i / mesh.x / mesh.y;
  return (z * fft.y + y) * fft.x + x;
}

template <bool pad>
__global__ void CopyMesh(double* padded, double* compact,
                         Oxs_CudaDemagGrid mesh, Oxs_CudaDemagGrid fft,
                         size_t mesh_size, size_t fft_size)
{
  const size_t i = static_cast<size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
  if(i >= mesh_size) return;
  const size_t j = PaddedIndex(i, mesh, fft);
  for(int component = 0; component < 3; ++component) {
    double& p = padded[component * fft_size + j];
    double& c = compact[component * mesh_size + i];
    if(pad) p = c;
    else c = p;
  }
}

// Gather whole padded rows so adjacent threads write adjacent FFT cells.
__global__ void PackSpins(double* padded, const double* spin, const double* ms,
                          Oxs_CudaDemagGrid mesh, Oxs_CudaDemagGrid fft,
                          unsigned int fft_size)
{
  const unsigned int i = blockIdx.x * blockDim.x + threadIdx.x;
  if(i >= fft_size) return;
  const unsigned int row = i / fft.x;
  const unsigned int x = i % fft.x;
  const unsigned int y = row % fft.y;
  const unsigned int z = row / fft.y;
  double mx = 0.0, my = 0.0, mz = 0.0;
  if(x < mesh.x && y < mesh.y && z < mesh.z) {
    const size_t j = (static_cast<size_t>(z)*mesh.y+y)*mesh.x+x;
    const double scale = ms[j];
    mx = scale*spin[3*j];
    my = scale*spin[3*j+1];
    mz = scale*spin[3*j+2];
  }
  const size_t plane = fft_size;
  padded[i] = mx;
  padded[plane+i] = my;
  padded[2*plane+i] = mz;
}

__global__ void DemagOutputs(const double* padded, const double* spin,
                             const double* ms, double* result,
                             Oxs_CudaDemagGrid mesh, Oxs_CudaDemagGrid fft,
                             size_t cells, size_t fft_size, double energy_factor,
                             Oxs_CudaDemagOutput layout)
{
  __shared__ double sums[block_size];
  const size_t i = static_cast<size_t>(blockIdx.x)*blockDim.x + threadIdx.x;
  double energy = 0.0;
  if(i < cells) {
    const size_t j = PaddedIndex(i,mesh,fft);
    const double hx = padded[j];
    const double hy = padded[fft_size+j];
    const double hz = padded[2*fft_size+j];
    const double mx = spin[3*i];
    const double my = spin[3*i+1];
    const double mz = spin[3*i+2];

    energy = energy_factor*ms[i]*(mx*hx + my*hy + mz*hz);
    if(layout.field != Oxs_CudaDemagOutput::Absent) {
      result[layout.field+i] = hx;
      result[layout.field+cells+i] = hy;
      result[layout.field+2*cells+i] = hz;
    }
    if(layout.energy != Oxs_CudaDemagOutput::Absent) {
      result[layout.energy+i] = energy;
    }
    if(layout.torque != Oxs_CudaDemagOutput::Absent) {
      result[layout.torque+i] = my*hz-mz*hy;
      result[layout.torque+cells+i] = mz*hx-mx*hz;
      result[layout.torque+2*cells+i] = mx*hy-my*hx;
    }
  }

  sums[threadIdx.x] = energy;
  for(unsigned stride = block_size/2; stride > 0; stride /= 2) {
    __syncthreads();
    if(threadIdx.x < stride) sums[threadIdx.x] += sums[threadIdx.x+stride];
  }
  if(threadIdx.x == 0) result[layout.partial+blockIdx.x] = sums[0];
}

__device__ void InterleaveVector(const double* src, double* dst, size_t n, size_t i)
{
  dst[3*i]   = src[i];
  dst[3*i+1] = src[n+i];
  dst[3*i+2] = src[2*n+i];
}

__global__ void PackCombinedOutputs(const double* src, double* dst, size_t n,
                                    Oxs_CudaDemagOutput layout, size_t count)
{
  const size_t i = static_cast<size_t>(blockIdx.x)*blockDim.x + threadIdx.x;
  if(i < count-layout.partial) dst[layout.partial+i] = src[layout.partial+i];
  if(i >= n) return;
  if(layout.field != Oxs_CudaDemagOutput::Absent) {
    InterleaveVector(src+layout.field,dst+layout.field,n,i);
  }
  if(layout.energy != Oxs_CudaDemagOutput::Absent) {
    dst[layout.energy+i] = src[layout.energy+i];
  }
  if(layout.torque != Oxs_CudaDemagOutput::Absent) {
    InterleaveVector(src+layout.torque,dst+layout.torque,n,i);
  }
}

__global__ void Convolve(cufftDoubleComplex* spectrum,
                         const Oxs_CudaDemagTensor* coefficients,
                         Oxs_CudaDemagGrid freq, size_t freq_size)
{
  const size_t i = static_cast<size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
  if(i >= freq_size) return;

  const int x = i % freq.x;
  int y = (i / freq.x) % freq.y;
  int z = i / freq.x / freq.y;
  const bool negative_y = y > freq.y / 2;
  const bool negative_z = z > freq.z / 2;
  if(negative_y) y = freq.y - y;
  if(negative_z) z = freq.z - z;
  const size_t tensor_index
    = (static_cast<size_t>(z) * (freq.y / 2 + 1) + y) * freq.x + x;
  Oxs_CudaDemagTensor a = coefficients[tensor_index];
  if(negative_y) a.xy = -a.xy;
  if(negative_z) a.xz = -a.xz;
  if(negative_y != negative_z) a.yz = -a.yz;

  const cufftDoubleComplex mx = spectrum[i];
  const cufftDoubleComplex my = spectrum[freq_size + i];
  const cufftDoubleComplex mz = spectrum[2 * freq_size + i];
  spectrum[i] = make_cuDoubleComplex(a.xx * mx.x + a.xy * my.x + a.xz * mz.x,
                                    a.xx * mx.y + a.xy * my.y + a.xz * mz.y);
  spectrum[freq_size + i]
    = make_cuDoubleComplex(a.xy * mx.x + a.yy * my.x + a.yz * mz.x,
                           a.xy * mx.y + a.yy * my.y + a.yz * mz.y);
  spectrum[2 * freq_size + i]
    = make_cuDoubleComplex(a.xz * mx.x + a.yz * my.x + a.zz * mz.x,
                           a.xz * mx.y + a.yz * my.y + a.zz * mz.y);
}

}  // namespace

struct Oxs_CudaDemagPlan {
  Oxs_CudaDemagGrid mesh, fft, freq;
  size_t mesh_size, fft_size, freq_size;
  int device = -1;
  double* compact = nullptr;
  double* ms = nullptr;
  double* output = nullptr;
  double* pinned_buffer = nullptr;
  double* padded = nullptr;
  cufftDoubleComplex* spectrum = nullptr;
  Oxs_CudaDemagTensor* coefficients = nullptr;
  cufftHandle forward = 0;
  cufftHandle inverse = 0;
  cudaEvent_t events[Oxs_CudaDemagTiming::Count + 1] = {};

  ~Oxs_CudaDemagPlan()
  {
    for(auto event : events) if(event) cudaEventDestroy(event);
    if(inverse) cufftDestroy(inverse);
    if(forward) cufftDestroy(forward);
    if(coefficients) cudaFree(coefficients);
    if(spectrum) cudaFree(spectrum);
    if(padded) cudaFree(padded);
    if(compact) cudaFree(compact);
    if(ms) cudaFree(ms);
    if(output) cudaFree(output);
    if(pinned_buffer) cudaFreeHost(pinned_buffer);
  }
};

Oxs_CudaDemagPlan* Oxs_CudaDemagCreate(
    Oxs_CudaDemagGrid mesh, Oxs_CudaDemagGrid fft,
    const Oxs_CudaDemagTensor* coefficients, bool profile, bool pinned,
    bool pack_on_gpu, bool post_on_gpu, bool merge_partials,
    char* error, size_t error_size)
{
  if(!FitsPlan(fft) || !FitsPlan(mesh)
     || mesh.x > fft.x || mesh.y > fft.y || mesh.z > fft.z) {
    std::snprintf(error, error_size, "Mesh exceeds cuFFT plan dimensions");
    return nullptr;
  }
  std::unique_ptr<Oxs_CudaDemagPlan> plan(new(std::nothrow) Oxs_CudaDemagPlan);
  if(!plan) {
    std::snprintf(error, error_size, "Unable to allocate cuFFT plan state");
    return nullptr;
  }
  plan->mesh = mesh;
  plan->fft = fft;
  plan->freq = {fft.x / 2 + 1, fft.y, fft.z};
  plan->mesh_size = CellCount(mesh);
  plan->fft_size = CellCount(fft);
  plan->freq_size = CellCount(plan->freq);
  const size_t tensor_size
    = CellCount({plan->freq.x, fft.y / 2 + 1, fft.z / 2 + 1});
  int dims[] = {fft.z, fft.y, fft.x};
  int real_embed[] = {fft.z, fft.y, fft.x};
  int complex_embed[] = {fft.z, fft.y, plan->freq.x};
  const int real_distance = static_cast<int>(plan->fft_size);
  const int complex_distance = static_cast<int>(plan->freq_size);
  if(!Check(cudaGetDevice(&plan->device),"Selecting demag CUDA device",error,error_size)
     || !Check(Allocate(plan->compact, 3 * plan->mesh_size),
            "Allocating compact mesh", error, error_size)
     || !Check(Allocate(plan->padded, 3 * plan->fft_size),
               "Allocating padded mesh", error, error_size)
     || !Check(Allocate(plan->spectrum, 3 * plan->freq_size),
               "Allocating spectrum", error, error_size)
     || !Check(Allocate(plan->coefficients, tensor_size),
               "Allocating demag tensor", error, error_size)
     || !Check(cudaMemcpy(plan->coefficients, coefficients,
                          tensor_size * sizeof(*coefficients),
                          cudaMemcpyHostToDevice),
               "Uploading demag tensor", error, error_size)
     || !Check(cufftPlanMany(&plan->forward, 3, dims, real_embed, 1,
                            real_distance, complex_embed, 1, complex_distance,
                            CUFFT_D2Z, 3),
               "Creating forward transform", error, error_size)
     || !Check(cufftPlanMany(&plan->inverse, 3, dims, complex_embed, 1,
                            complex_distance, real_embed, 1, real_distance,
                            CUFFT_Z2D, 3),
               "Creating inverse transform", error, error_size)) {
    return nullptr;
  }
  if(pack_on_gpu && !Check(Allocate(plan->ms,plan->mesh_size),
                          "Allocating GPU saturation magnetization", error, error_size)) {
    return nullptr;
  }
  const Oxs_CudaDemagOutput full(plan->mesh_size,true,true,true);
  size_t host_count = 3*plan->mesh_size;
  if(post_on_gpu) host_count = merge_partials ? full.partial+full.MergedPartialCapacity() : full.count;
  if(post_on_gpu && !Check(Allocate(plan->output,host_count),
                          "Allocating GPU demag outputs", error, error_size)) {
    return nullptr;
  }
  if(pinned && !Check(cudaMallocHost(reinterpret_cast<void**>(&plan->pinned_buffer),
                                    host_count * sizeof(double)),
                       "Allocating pinned host buffer", error, error_size)) {
    return nullptr;
  }
  if(profile) {
    for(auto& event : plan->events) {
      if(!Check(cudaEventCreate(&event), "Creating profile event", error, error_size)) {
        return nullptr;
      }
    }
  }
  return plan.release();
}

bool Oxs_CudaDemagSetMs(Oxs_CudaDemagPlan* plan, const void* ms,
                       char* error, size_t error_size)
{
  return Check(cudaMemcpy(plan->ms,ms,plan->mesh_size*sizeof(double),
                          cudaMemcpyHostToDevice),
               "Uploading saturation magnetization", error, error_size);
}

int Oxs_CudaDemagApply(Oxs_CudaDemagPlan* plan, const void* input, const void* device_input, double* result,
                       const Oxs_CudaDemagOutput* layout, double energy_factor, bool defer_outputs, bool defer_partials,
                       Oxs_CudaDemagTiming* timing, char* error, size_t error_size)
{
  const size_t compact_bytes = 3 * plan->mesh_size * sizeof(double);
  const size_t mesh_blocks = (plan->mesh_size + block_size - 1) / block_size;
  const size_t freq_blocks = (plan->freq_size + block_size - 1) / block_size;

  using Stage = Oxs_CudaDemagTiming;
  const auto record = [&](int boundary) {
    return !timing || Check(cudaEventRecord(plan->events[boundary]),
                            "Recording profile event", error, error_size);
  };

  if(!record(Stage::Upload)
     || (!device_input && !Check(cudaMemcpy(plan->compact,input,compact_bytes,cudaMemcpyHostToDevice),
                                 "Uploading magnetization",error,error_size))
     || !record(Stage::Pad)) return 0;

  const double* spins = device_input ? static_cast<const double*>(device_input) : plan->compact;
  if(plan->ms) {
    const size_t fft_blocks = (plan->fft_size + block_size - 1) / block_size;
    PackSpins<<<fft_blocks, block_size>>>(plan->padded, spins, plan->ms,
                                         plan->mesh, plan->fft, plan->fft_size);
  } else {
    if(!Check(cudaMemset(plan->padded, 0, 3 * plan->fft_size * sizeof(double)),
              "Clearing padded mesh", error, error_size)) return 0;
    CopyMesh<true><<<mesh_blocks, block_size>>>(
        plan->padded, plan->compact, plan->mesh, plan->fft,
        plan->mesh_size, plan->fft_size);
  }
  if(!Check(cudaGetLastError(), "Preparing padded magnetization", error, error_size)
     || !record(Stage::Forward)
     || !Check(cufftExecD2Z(plan->forward, plan->padded, plan->spectrum),
               "Transforming magnetization", error, error_size)
     || !record(Stage::Convolve)) return 0;

  Convolve<<<freq_blocks, block_size>>>(plan->spectrum, plan->coefficients,
                                       plan->freq, plan->freq_size);
  if(!Check(cudaGetLastError(), "Applying demag tensor", error, error_size)
     || !record(Stage::Inverse)
     || !Check(cufftExecZ2D(plan->inverse, plan->spectrum, plan->padded),
               "Transforming demag field", error, error_size)
     || !record(Stage::Crop)) return 0;

  const double* download = plan->compact;
  size_t download_bytes = compact_bytes;
  if(layout) {
    DemagOutputs<<<mesh_blocks, block_size>>>(
        plan->padded, spins, plan->ms, plan->output, plan->mesh,
        plan->fft, plan->mesh_size, plan->fft_size, energy_factor, *layout);
    download = plan->output;
    download_bytes = layout->count * sizeof(double);
  } else {
    CopyMesh<false><<<mesh_blocks, block_size>>>(
        plan->padded, plan->compact, plan->mesh, plan->fft,
        plan->mesh_size, plan->fft_size);
  }
  if(defer_outputs) {
    result += layout->partial;
    download += layout->partial;
    download_bytes -= layout->partial*sizeof(double);
  }
  if(!Check(cudaGetLastError(), "Preparing demag outputs", error, error_size)
     || !record(Stage::Download)
     || (!defer_partials
         && !Check(cudaMemcpy(result,download,download_bytes,cudaMemcpyDeviceToHost),
                   "Downloading demag outputs",error,error_size))) return 0;
  if(timing) {
    if(!record(Stage::Count)
       || !Check(cudaEventSynchronize(plan->events[Stage::Count]),
                 "Waiting for profile events", error, error_size)) return 0;
    for(int i = 0; i < Stage::Count; ++i) {
      float milliseconds = 0.0f;
      if(!Check(cudaEventElapsedTime(&milliseconds, plan->events[i], plan->events[i+1]),
                "Reading profile interval", error, error_size)) return 0;
      timing->gpu_ms[i] += milliseconds;
    }
  }
  return 1;
}

double* Oxs_CudaDemagDeviceOutput(Oxs_CudaDemagPlan* plan) { return plan->output; }

bool Oxs_CudaDemagDownloadOutput(void* context, double* host, size_t offset, size_t count,
                                unsigned mask, bool& packed, char* error,
                                size_t error_size)
{
  auto* plan = static_cast<Oxs_CudaDemagPlan*>(context);
  const double* device = plan->output+offset;
  // The inverse FFT workspace is idle after demag has produced its outputs.
  packed = packed && (mask & 5u) && count <= 3*plan->fft_size;
  if(packed) {
    const size_t n = plan->mesh_size;
    const Oxs_CudaDemagOutput layout(n,mask & 1u,mask & 2u,mask & 4u);
    PackCombinedOutputs<<<(n+block_size-1)/block_size,block_size>>>(
        device,plan->padded,n,layout,count);
    if(!Check(cudaGetLastError(),"Packing combined CUDA outputs",error,error_size)) return false;
    device = plan->padded;
  }
  return Check(cudaMemcpy(host,device,count*sizeof(double),cudaMemcpyDeviceToHost),
               "Downloading combined CUDA outputs",error,error_size);
}

const void* Oxs_CudaDemagDeviceSpins(const Oxs_CudaDemagPlan* plan, int& device)
{
  device = plan->device;
  return plan->ms && plan->output ? plan->compact : nullptr;
}

double* Oxs_CudaDemagPinnedBuffer(Oxs_CudaDemagPlan* plan)
{
  return plan->pinned_buffer;
}

void Oxs_CudaDemagDestroy(Oxs_CudaDemagPlan* plan)
{
  delete plan;
}

bool Oxs_CudaDemagRegisterHost(void* ptr, size_t bytes)
{
  if(cudaHostRegister(ptr,bytes,cudaHostRegisterPortable) == cudaSuccess) return true;
  // Registration is optional. Clear its error before continuing on the normal path.
  cudaGetLastError();
  return false;
}

void Oxs_CudaDemagUnregisterHost(void* ptr)
{
  cudaHostUnregister(ptr);
}
