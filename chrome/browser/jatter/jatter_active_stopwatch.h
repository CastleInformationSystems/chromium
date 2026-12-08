#ifndef CHROME_BROWSER_JATTER_JATTER_ACTIVE_STOPWATCH_H_
#define CHROME_BROWSER_JATTER_JATTER_ACTIVE_STOPWATCH_H_

#include "base/memory/raw_ptr.h"
#include "base/time/time.h"

namespace base {
class TickClock;
}

// Measures how long a page has been in the foreground. Elapsed() always
// includes the segment that is still running, so a page that stays visible
// until the user navigates away reports its full time.
class JatterActiveStopwatch {
 public:
  explicit JatterActiveStopwatch(const base::TickClock* clock);
  ~JatterActiveStopwatch();

  JatterActiveStopwatch(const JatterActiveStopwatch&) = delete;
  JatterActiveStopwatch& operator=(const JatterActiveStopwatch&) = delete;

  // The page became visible. No-op if it's already running.
  void Resume();

  // The page was hidden. Folds the running segment into the total. No-op if
  // it's already paused.
  void Pause();

  // The foreground time so far, including the running segment.
  base::TimeDelta Elapsed() const;

  // Starts over for a new page, running if the page is visible.
  void Reset(bool running);

  bool is_running() const { return !running_since_.is_null(); }

 private:
  raw_ptr<const base::TickClock> clock_;
  base::TimeTicks running_since_;  // Null while paused.
  base::TimeDelta accumulated_;
};

#endif  // CHROME_BROWSER_JATTER_JATTER_ACTIVE_STOPWATCH_H_
