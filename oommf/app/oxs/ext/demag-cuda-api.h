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

struct Oxs_CudaDemagOutput {
  static constexpr size_t Absent = static_cast<size_t>(-1);
  static constexpr unsigned BlockSize = 256;

  size_t field, energy, torque, partial, count;

  // Reserve one energy array per producer, plus exchange angle maxima.
  size_t MergedPartialCapacity() const { return 4*(count-partial); }

  unsigned Mask() const
  {
    return (field != Absent ? 1u : 0u) | (energy != Absent ? 2u : 0u)
           | (torque != Absent ? 4u : 0u);
  }

  Oxs_CudaDemagOutput(size_t cells, bool need_field, bool need_energy,
                      bool need_torque)
    : field(need_field ? 0 : Absent),
      energy(need_energy ? 3*cells*need_field : Absent),
      torque(need_torque ? cells*(3*need_field + need_energy) : Absent),
      partial(cells*(3*need_field + need_energy + 3*need_torque)),
      count(partial + (cells+BlockSize-1)/BlockSize) {}
};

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
    bool pack_on_gpu, bool post_on_gpu, bool merge_partials,
    char* error, size_t error_size);

// Upload the immutable saturation magnetization for GPU packing.
bool Oxs_CudaDemagSetMs(Oxs_CudaDemagPlan* plan, const void* ms,
                       char* error, size_t error_size);

// Input is Ms*m in three component planes, or interleaved unit spins when
// packing on GPU. Input and output may share a buffer. Without a layout,
// output is H in three component planes. With a layout, each requested
// field or torque occupies three planes followed by block sums at partial.
int Oxs_CudaDemagApply(Oxs_CudaDemagPlan* plan, const void* input, const void* device_input, double* result,
                       const Oxs_CudaDemagOutput* layout, double energy_factor, bool defer_outputs, bool defer_partials,
                       Oxs_CudaDemagTiming* timing, char* error, size_t error_size);

double* Oxs_CudaDemagDeviceOutput(Oxs_CudaDemagPlan* plan);
// packed requests interleaved vectors and reports the layout actually returned.
bool Oxs_CudaDemagDownloadOutput(void* context, double* host, size_t offset, size_t count,
                                unsigned mask, bool& packed, char* error,
                                size_t error_size);

// Available only after a successful apply with GPU packing and postprocessing.
const void* Oxs_CudaDemagDeviceSpins(const Oxs_CudaDemagPlan* plan, int& device);

double* Oxs_CudaDemagPinnedBuffer(Oxs_CudaDemagPlan* plan);

bool Oxs_CudaDemagRegisterHost(void* ptr, size_t bytes);
void Oxs_CudaDemagUnregisterHost(void* ptr);

void Oxs_CudaDemagDestroy(Oxs_CudaDemagPlan* plan);

#endif
