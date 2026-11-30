#ifndef OXS_PROFILE_H
#define OXS_PROFILE_H

#include <chrono>

// Optional wall time measurement, including functions with early returns.
class Oxs_ScopedProfile {
public:
  explicit Oxs_ScopedProfile(double* seconds)
    : total(seconds), start(total ? Clock::now() : Clock::time_point{}) {}
  ~Oxs_ScopedProfile()
  {
    if(total) {
      *total += std::chrono::duration<double>(Clock::now() - start).count();
    }
  }

  Oxs_ScopedProfile(const Oxs_ScopedProfile&) = delete;
  Oxs_ScopedProfile& operator=(const Oxs_ScopedProfile&) = delete;

private:
  using Clock = std::chrono::steady_clock;
  double* total;
  Clock::time_point start;
};

#endif
