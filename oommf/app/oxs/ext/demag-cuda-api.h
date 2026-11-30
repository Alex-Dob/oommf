#ifndef OXS_DEMAG_CUDA_API_H
#define OXS_DEMAG_CUDA_API_H

#include <stddef.h>

// The CPU and CUDA builds share this ABI without depending on each
// other's compiler flags or data types.
struct Oxs_CudaDemagTensor {
  double xx, xy, xz, yy, yz, zz;
};

struct Oxs_CudaDemagGrid {
  int x, y, z;
};

struct Oxs_CudaDemagPlan;

extern "C" {
// Tensor coefficients are ordered x-fastest over the nonnegative
// frequencies. They include the normalization for the inverse cuFFT.
Oxs_CudaDemagPlan* Oxs_CudaDemagCreate_v1(
    Oxs_CudaDemagGrid mesh, Oxs_CudaDemagGrid fft,
    const Oxs_CudaDemagTensor* coefficients, char* error, size_t error_size);

// Input M and output H share a host buffer with three component planes.
// Each plane contains the unpadded mesh in x-fastest order.
int Oxs_CudaDemagApply_v1(Oxs_CudaDemagPlan* plan, double* magnetization_field,
                          char* error, size_t error_size);

void Oxs_CudaDemagDestroy_v1(Oxs_CudaDemagPlan* plan);
}

#endif
