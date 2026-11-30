#ifndef OXS_UNIFORMEXCHANGE_CUDA_API_H
#define OXS_UNIFORMEXCHANGE_CUDA_API_H

#include "demag-cuda-api.h"

struct Oxs_CudaExchangeMesh {
  Oxs_CudaDemagGrid dims;
  bool periodic[3];
  double weight[3];
};

struct Oxs_CudaExchangePlan;

Oxs_CudaExchangePlan* Oxs_CudaExchangeCreate(size_t cells, char* error, size_t error_size);
void Oxs_CudaExchangeDestroy(Oxs_CudaExchangePlan* plan);
bool Oxs_CudaExchangeSetMsInverse(Oxs_CudaExchangePlan* plan, const void* values,
                                 char* error, size_t error_size);

// Spin is interleaved. Field and torque are returned in component planes.
// Block angle maxima follow the energy block sums described by layout.
const double* Oxs_CudaExchangeApply(Oxs_CudaExchangePlan* plan, const void* spin,
                                   const void* shared_spin, int shared_device, bool& reused,
                              double* sum_output, double* merged_partials, bool& deferred,
                                   Oxs_CudaExchangeMesh mesh, double field_factor,
                                   Oxs_CudaDemagOutput layout, char* error, size_t error_size);

#endif
