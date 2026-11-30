#ifndef OXS_CUDA_SPIN_SCOPE_H
#define OXS_CUDA_SPIN_SCOPE_H

class Oxs_SimState;

// A published view is borrowed from a CUDA energy term's workspace and
// is valid only during the current aggregate evaluation on the host thread.
class Oxs_CudaSpinScope {
public:
  struct View {
    const void* spins = nullptr;
    int device = -1;
  };

  explicit Oxs_CudaSpinScope(const Oxs_SimState& state)
    : previous(current), evaluation_state(&state)
  {
    Invalidate();
    current = this;
  }

  ~Oxs_CudaSpinScope() { current = previous; }

  Oxs_CudaSpinScope(const Oxs_CudaSpinScope&) = delete;
  Oxs_CudaSpinScope& operator=(const Oxs_CudaSpinScope&) = delete;

  static void Invalidate()
  {
    if(current) current->view = View{};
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
};

#endif
