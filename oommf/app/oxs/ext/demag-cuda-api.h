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

// Tensor coefficients are ordered x-fastest over the nonnegative
// frequencies. They include the normalization for the inverse cuFFT.
Oxs_CudaDemagPlan* Oxs_CudaDemagCreate(
    Oxs_CudaDemagGrid mesh, Oxs_CudaDemagGrid fft,
    const Oxs_CudaDemagTensor* coefficients, char* error, size_t error_size);

// Input M and output H share a host buffer with three component planes.
// Each plane contains the unpadded mesh in x-fastest order.
int Oxs_CudaDemagApply(Oxs_CudaDemagPlan* plan, double* magnetization_field,
                          char* error, size_t error_size);

void Oxs_CudaDemagDestroy(Oxs_CudaDemagPlan* plan);

#endif
