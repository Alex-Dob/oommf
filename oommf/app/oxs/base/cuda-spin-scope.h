#ifndef OXS_CUDA_SPIN_SCOPE_H
#define OXS_CUDA_SPIN_SCOPE_H

#include <stddef.h>

class Oxs_SimState;

// A published view is borrowed from a CUDA energy term's workspace and
// is valid only during the current aggregate evaluation on the host thread.
class Oxs_CudaSpinScope {
public:
  struct View {
    const void* spins = nullptr;
    int device = -1;
  };

  struct SumView {
    double* device_output = nullptr;
    size_t values = 0;
    unsigned mask = 0;
  };
  using Download = bool (*)(void*, double*, size_t, unsigned, bool&, char*, size_t);

  explicit Oxs_CudaSpinScope(const Oxs_SimState& state)
    : previous(current), evaluation_state(&state)
  {
    Invalidate();
    current = this;
  }

  ~Oxs_CudaSpinScope() { current = previous; }

  Oxs_CudaSpinScope(const Oxs_CudaSpinScope&) = delete;
  Oxs_CudaSpinScope& operator=(const Oxs_CudaSpinScope&) = delete;

  // A sole non-chunk term can initialize the aggregate arrays after all
  // chunk terms have prepared their contributions.
  void AllowSum(bool allow) { can_sum = allow; }
  static bool CanStartSum(const Oxs_SimState& state)
  {
    return current && current->evaluation_state == &state && current->can_sum
      && !current->sum_overwritten;
  }
  static void PublishSum(const Oxs_SimState& state, SumView sum,
                         double* host, void* context, Download download, bool pack)
  {
    if(CanStartSum(state)) {
      current->sum = sum;
      current->host_output = host;
      current->download_sum = download;
      current->download_context = context;
      current->pack_sum = pack;
    }
  }
  static SumView GetSum(const Oxs_SimState& state)
  {
    return CanStartSum(state) ? current->sum : SumView{};
  }
  bool FinishSum(bool& packed, char* error, size_t error_size) const
  {
    packed = pack_sum;
    return download_sum(download_context,host_output,sum.values,sum.mask,
                        packed,error,error_size);
  }
  bool SumOverwritten() const { return sum_overwritten; }
  const double* SummedOutput() const { return host_output; }
  size_t SummedOutputBytes() const { return sum.values*sizeof(double); }

  static void Invalidate()
  {
    if(current) {
      current->view = View{};
      if(current->sum.device_output) current->sum_overwritten = true;
    }
  }
  static void Publish(const Oxs_SimState& state, View spins)
  {
    if(current && current->evaluation_state == &state) current->view = spins;
  }
  static View Get(const Oxs_SimState& state)
  {
    return current && current->evaluation_state == &state ? current->view : View{};
  }

private:
  static thread_local Oxs_CudaSpinScope* current;
  Oxs_CudaSpinScope* const previous;
  const Oxs_SimState* const evaluation_state;
  View view;
  bool can_sum = false;
  bool sum_overwritten = false;
  SumView sum;
  double* host_output = nullptr;
  Download download_sum = nullptr;
  void* download_context = nullptr;
  bool pack_sum = false;
};

#endif
