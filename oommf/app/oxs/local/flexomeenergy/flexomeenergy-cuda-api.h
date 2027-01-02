#ifndef OXS_FLEXOMEENERGY_CUDA_API_H
#define OXS_FLEXOMEENERGY_CUDA_API_H

#include "demag-cuda-api.h"

struct FlexoMECudaPlan;

struct FlexoMECudaGrid {
  Oxs_CudaDemagGrid dims;
  double inv_dx, inv_dy, inv_dz;
  double b1, b2, field_factor;
  int edmi_boundary;
};

FlexoMECudaPlan* FlexoMECudaCreate(size_t cells, const void* electric,
                                 char* error, size_t error_size);
void FlexoMECudaDestroy(FlexoMECudaPlan*);
bool FlexoMECudaSetMaterial(FlexoMECudaPlan*, const void* ms, const void* inverse,
                           char* error, size_t error_size);
const double* FlexoMECudaApply(FlexoMECudaPlan*, const void* spin,
                              const void* shared_spin, int shared_device, bool& reused,
                              double* sum_output, double* merged_partials, bool& deferred,
                              FlexoMECudaGrid, Oxs_CudaDemagOutput,
                              char* error, size_t error_size);

#endif
