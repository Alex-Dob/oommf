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
    char* error, size_t error_size);

// Input M and output H share a host buffer with three component planes.
// Each plane contains the unpadded mesh in x-fastest order.
int Oxs_CudaDemagApply(Oxs_CudaDemagPlan* plan, double* magnetization_field,
                       Oxs_CudaDemagTiming* timing, char* error, size_t error_size);

double* Oxs_CudaDemagPinnedBuffer(Oxs_CudaDemagPlan* plan);

void Oxs_CudaDemagDestroy(Oxs_CudaDemagPlan* plan);

#endif
