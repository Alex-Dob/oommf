#ifndef OXS_RKF_CUDA_API_H
#define OXS_RKF_CUDA_API_H

#include <stddef.h>

struct Oxs_CudaRkfWorkspace;
struct Oxs_CudaRkfCoefficients {
  double weights[6];
};

struct Oxs_CudaRkfStaticField {
  double field[3];
  double axis[3];
  double anisotropy;
};

Oxs_CudaRkfWorkspace* Oxs_CudaRkfCreate(size_t cells);
void Oxs_CudaRkfDestroy(Oxs_CudaRkfWorkspace*);
bool Oxs_CudaRkfSetMaterial(Oxs_CudaRkfWorkspace*, const double* ms,
                            const double* alpha, const double* gamma);
bool Oxs_CudaRkfStart(Oxs_CudaRkfWorkspace*, const void* spin, const void* derivative);
const void* Oxs_CudaRkfAdvance(Oxs_CudaRkfWorkspace*, unsigned stage,
                              const double* torque, bool precess, double step,
                              Oxs_CudaRkfCoefficients, Oxs_CudaRkfStaticField);
bool Oxs_CudaRkfDownload(Oxs_CudaRkfWorkspace*, Oxs_CudaRkfCoefficients error_weights,
                         void* spin, void* error, double* norm_span); // min/max squared norm

#endif
