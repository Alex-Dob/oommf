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
    size_t producer_partials = 0;
    size_t partial_capacity = 0;
  };
  struct Partials {
    double* device = nullptr;
    const double* host = nullptr;
  };
  using Download = bool (*)(void*, double*, size_t, size_t, unsigned, bool&, char*, size_t);

  explicit Oxs_CudaSpinScope(const Oxs_SimState& state, const void* device_spins = nullptr)
    : previous(current), evaluation_state(&state), stage_spins(device_spins)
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
      current->partial_count = sum.producer_partials;
      current->merged_transfers = sum.producer_partials ? 1 : 0;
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
  static Partials ReservePartials(const Oxs_SimState& state, size_t count)
  {
    if(!CanStartSum(state) || count > current->sum.partial_capacity-current->partial_count) {
      return {};
    }
    const size_t offset = current->sum.values + current->partial_count;
    current->partial_count += count;
    ++current->merged_transfers;
    Partials result;
    result.device = current->sum.device_output+offset;
    result.host = current->host_output+offset;
    return result;
  }
  static void CancelPartials(const Oxs_SimState& state, size_t count)
  {
    if(CanStartSum(state)) {
      current->partial_count -= count;
      --current->merged_transfers;
    }
  }
  bool FinishSum(bool& packed, char* error, size_t error_size) const
  {
    packed = pack_sum;
    const unsigned mask = output_offset ? sum.mask & ~2u : sum.mask;
    return download_sum(download_context,host_output+output_offset,output_offset,
                        sum.values+partial_count-output_offset,mask,packed,error,error_size);
  }
  // With no field preceding the density, omit the leading density plane.
  void OmitLeadingEnergy(size_t cells) { output_offset = cells; }
  bool SumOverwritten() const { return sum_overwritten; }
  const double* SummedOutput() const { return host_output ? host_output+output_offset : nullptr; }
  size_t SummedOutputBytes() const { return (sum.values+partial_count-output_offset)*sizeof(double); }
  unsigned MergedTransfers() const { return merged_transfers; }
  size_t ProducerPartials() const { return sum.producer_partials; }
  const double* ProducerPartialsData() const { return host_output+sum.values; }

  static const void* StageSpins(const Oxs_SimState& state)
  {
    return current && current->evaluation_state == &state ? current->stage_spins : nullptr;
  }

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
  const void* const stage_spins;
  View view;
  bool can_sum = false;
  bool sum_overwritten = false;
  SumView sum;
  size_t partial_count = 0;
  size_t output_offset = 0;
  unsigned merged_transfers = 0;
  double* host_output = nullptr;
  Download download_sum = nullptr;
  void* download_context = nullptr;
  bool pack_sum = false;
};

#endif
