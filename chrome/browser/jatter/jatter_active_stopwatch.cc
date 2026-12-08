#include "chrome/browser/jatter/jatter_active_stopwatch.h"

#include "base/time/tick_clock.h"

JatterActiveStopwatch::JatterActiveStopwatch(const base::TickClock* clock)
    : clock_(clock) {}

JatterActiveStopwatch::~JatterActiveStopwatch() = default;

void JatterActiveStopwatch::Resume() {
  if (is_running()) {
    return;
  }
  running_since_ = clock_->NowTicks();
}

void JatterActiveStopwatch::Pause() {
  if (!is_running()) {
    return;
  }
  accumulated_ += clock_->NowTicks() - running_since_;
  running_since_ = base::TimeTicks();
}

base::TimeDelta JatterActiveStopwatch::Elapsed() const {
  if (!is_running()) {
    return accumulated_;
  }
  return accumulated_ + (clock_->NowTicks() - running_since_);
}

void JatterActiveStopwatch::Reset(bool running) {
  accumulated_ = base::TimeDelta();
  running_since_ = running ? clock_->NowTicks() : base::TimeTicks();
}
