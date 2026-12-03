#include "chrome/browser/jatter/jatter_active_stopwatch.h"

#include "base/test/simple_test_tick_clock.h"
#include "base/time/time.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {

class JatterActiveStopwatchTest : public testing::Test {
 protected:
  JatterActiveStopwatchTest() { clock_.Advance(base::Seconds(1000)); }

  base::SimpleTestTickClock clock_;
};

// The regression: a page that stays visible until the user navigates away
// must report its whole visible time, not zero.
TEST_F(JatterActiveStopwatchTest, VisibleUntilNavigationCountsRunningSegment) {
  JatterActiveStopwatch stopwatch(&clock_);
  stopwatch.Reset(/*running=*/true);

  clock_.Advance(base::Seconds(42));

  EXPECT_EQ(base::Seconds(42), stopwatch.Elapsed());
}

TEST_F(JatterActiveStopwatchTest, SumsVisibleStretchesAroundAHiddenOne) {
  JatterActiveStopwatch stopwatch(&clock_);
  stopwatch.Reset(/*running=*/true);

  clock_.Advance(base::Seconds(10));
  stopwatch.Pause();
  clock_.Advance(base::Seconds(300));  // Hidden: not counted.
  stopwatch.Resume();
  clock_.Advance(base::Seconds(5));

  EXPECT_EQ(base::Seconds(15), stopwatch.Elapsed());
}

TEST_F(JatterActiveStopwatchTest, NeverVisibleIsZero) {
  JatterActiveStopwatch stopwatch(&clock_);
  stopwatch.Reset(/*running=*/false);

  clock_.Advance(base::Seconds(60));

  EXPECT_TRUE(stopwatch.Elapsed().is_zero());
}

TEST_F(JatterActiveStopwatchTest, ResumeWhileRunningDoesNotRestart) {
  JatterActiveStopwatch stopwatch(&clock_);
  stopwatch.Reset(/*running=*/true);

  clock_.Advance(base::Seconds(7));
  stopwatch.Resume();
  clock_.Advance(base::Seconds(3));

  EXPECT_EQ(base::Seconds(10), stopwatch.Elapsed());
}

TEST_F(JatterActiveStopwatchTest, PauseWhilePausedIsNoOp) {
  JatterActiveStopwatch stopwatch(&clock_);
  stopwatch.Reset(/*running=*/true);

  clock_.Advance(base::Seconds(4));
  stopwatch.Pause();
  clock_.Advance(base::Seconds(20));
  stopwatch.Pause();

  EXPECT_EQ(base::Seconds(4), stopwatch.Elapsed());
  EXPECT_FALSE(stopwatch.is_running());
}

TEST_F(JatterActiveStopwatchTest, ResetStartsOverForANewPage) {
  JatterActiveStopwatch stopwatch(&clock_);
  stopwatch.Reset(/*running=*/true);
  clock_.Advance(base::Seconds(30));

  stopwatch.Reset(/*running=*/true);
  EXPECT_TRUE(stopwatch.Elapsed().is_zero());
  clock_.Advance(base::Seconds(2));
  EXPECT_EQ(base::Seconds(2), stopwatch.Elapsed());

  stopwatch.Reset(/*running=*/false);
  clock_.Advance(base::Seconds(9));
  EXPECT_TRUE(stopwatch.Elapsed().is_zero());
  EXPECT_FALSE(stopwatch.is_running());
}

}  // namespace
