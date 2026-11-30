#ifndef OXS_DEMAG_CUDA_API_H
#define OXS_DEMAG_CUDA_API_H

#include <stddef.h>

// The host and CUDA translation units share these types without CUDA headers.
struct Oxs_CudaDemagTensor {
  double xx, xy, xz, yy, yz, zz;
};

struct Oxs_CudaDemagGrid {
  int x, y, z;
};

struct Oxs_CudaDemagPlan;

struct Oxs_CudaDemagTiming {
  // CUDA event intervals, in order from upload to download.
  enum Stage { Upload, Pad, Forward, Convolve, Inverse, Crop, Download, Count };
  double gpu_ms[Count] = {};
  double pack_seconds = 0.0;
  double apply_seconds = 0.0;
  double post_seconds = 0.0;
};

// Tensor coefficients are ordered x-fastest over the nonnegative
// frequencies. They include the normalization for the inverse cuFFT.
Oxs_CudaDemagPlan* Oxs_CudaDemagCreate(
    Oxs_CudaDemagGrid mesh, Oxs_CudaDemagGrid fft,
    const Oxs_CudaDemagTensor* coefficients, bool profile, bool pinned,
    bool pack_on_gpu,
    char* error, size_t error_size);

// Upload the immutable saturation magnetization for GPU packing.
bool Oxs_CudaDemagSetMs(Oxs_CudaDemagPlan* plan, const void* ms,
                       char* error, size_t error_size);

// Input is Ms*m in three component planes, or interleaved unit spins when
// packing on GPU. Output is H in three component planes in either mode.
// Input and output may share a buffer.
int Oxs_CudaDemagApply(Oxs_CudaDemagPlan* plan, const void* input, double* field,
                       Oxs_CudaDemagTiming* timing, char* error, size_t error_size);

double* Oxs_CudaDemagPinnedBuffer(Oxs_CudaDemagPlan* plan);

void Oxs_CudaDemagDestroy(Oxs_CudaDemagPlan* plan);

#endif
