#ifndef OXS_RKF_CUDA_API_H
#define OXS_RKF_CUDA_API_H

#include <stddef.h>
#include <memory>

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
enum class Oxs_CudaRkfInput { Host, Retry, Endpoint };
bool Oxs_CudaRkfStart(Oxs_CudaRkfWorkspace*, Oxs_CudaRkfInput, const void* spin,
                      const void* derivative);
const void* Oxs_CudaRkfAdvance(Oxs_CudaRkfWorkspace*, unsigned stage,
                              const double* torque, bool precess, double step,
                              Oxs_CudaRkfCoefficients, Oxs_CudaRkfStaticField);
struct Oxs_CudaRkfDiagnostics {
  double max_error_sq;
  double max_derivative_sq;
  double dissipation;
  double magnetization[3];
  double magnetization_rate[3];
  double energy_delta;
  double energy_variance;
  double initial_energy;
  double candidate_energy;
  double min_norm_sq;
  double max_norm_sq;
  double max_spin_delta_sq;
};

bool Oxs_CudaRkfDownloadSpin(Oxs_CudaRkfWorkspace*, void* spin, double* norm_span);
struct Oxs_CudaRkfSpin;
std::shared_ptr<const Oxs_CudaRkfSpin> Oxs_CudaRkfRetainSpin(Oxs_CudaRkfWorkspace*);
bool Oxs_CudaRkfDownloadAcceptedSpin(const Oxs_CudaRkfSpin&,void* spin);
void Oxs_CudaRkfSpinCounts(const Oxs_CudaRkfWorkspace*,unsigned long long& retained,
                           unsigned long long& downloaded);
bool Oxs_CudaRkfFinish(Oxs_CudaRkfWorkspace*, const double* torque, const double* density,
                       bool precess, double volume, double mu0, Oxs_CudaRkfStaticField,
                       Oxs_CudaRkfCoefficients, double endpoint_weight);
bool Oxs_CudaRkfSetEnergy(Oxs_CudaRkfWorkspace*,const double*);
bool Oxs_CudaRkfGetEnergy(Oxs_CudaRkfWorkspace*,double*);
void Oxs_CudaRkfAcceptEnergy(Oxs_CudaRkfWorkspace*);
bool Oxs_CudaRkfDownloadDiagnostics(Oxs_CudaRkfWorkspace*,Oxs_CudaRkfDiagnostics&);
bool Oxs_CudaRkfDownloadDerivative(Oxs_CudaRkfWorkspace*,bool endpoint,void* derivative);
bool Oxs_CudaRkfDownloadError(Oxs_CudaRkfWorkspace*, Oxs_CudaRkfCoefficients, void* error);

#endif
