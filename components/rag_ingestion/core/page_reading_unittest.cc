// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/rag_ingestion/core/page_reading.h"

#include <utility>

#include "base/values.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace rag_ingestion {
namespace {

// Feeds `length` until the tracker says to read. Returns how many probes
// that took, or 0 if it hadn't after `limit`.
int ProbesUntilRead(TextSettleTracker& tracker, int64_t length, int limit) {
  for (int i = 1; i <= limit; ++i) {
    if (tracker.OnProbe(length)) {
      return i;
    }
  }
  return 0;
}

TEST(PageReadingTest, ParsesExtractionResult) {
  base::DictValue result;
  result.Set("text", "Inbox Sent Drafts");
  result.Set("pw", true);
  base::ListValue links;
  links.Append(base::DictValue()
                   .Set("h", "https://mail.example/logout")
                   .Set("t", "Sign out"));
  links.Append(base::DictValue().Set("t", "Log in"));  // A button.
  links.Append("not a link");
  result.Set("links", std::move(links));

  PageSignals signals = ParsePageSignals(base::Value(std::move(result)));
  EXPECT_EQ("Inbox Sent Drafts", signals.text);
  EXPECT_TRUE(signals.password_visible);
  ASSERT_EQ(2u, signals.auth_links.size());
  EXPECT_EQ("https://mail.example/logout", signals.auth_links[0].href);
  EXPECT_EQ("Sign out", signals.auth_links[0].text);
  EXPECT_EQ("", signals.auth_links[1].href);
  EXPECT_EQ("Log in", signals.auth_links[1].text);
}

TEST(PageReadingTest, MalformedResultReadsAsEmpty) {
  PageSignals signals = ParsePageSignals(base::Value("text"));
  EXPECT_TRUE(signals.text.empty());
  EXPECT_FALSE(signals.password_visible);
  EXPECT_TRUE(signals.auth_links.empty());

  signals = ParsePageSignals(
      base::Value(base::DictValue().Set("text", 3).Set("pw", "yes")));
  EXPECT_TRUE(signals.text.empty());
  EXPECT_FALSE(signals.password_visible);
}

TEST(PageReadingTest, LongTextSettlesAfterTwoQuietProbes) {
  TextSettleTracker tracker;
  EXPECT_EQ(3, ProbesUntilRead(tracker, 5000, 20));
}

TEST(PageReadingTest, ShortTextSettlesAfterFourQuietProbes) {
  TextSettleTracker tracker;
  EXPECT_EQ(5, ProbesUntilRead(tracker, 80, 20));
}

TEST(PageReadingTest, SmallChangesCountAsSettled) {
  // A clock or a counter changes a few characters each time.
  TextSettleTracker tracker;
  EXPECT_FALSE(tracker.OnProbe(3000));
  EXPECT_FALSE(tracker.OnProbe(3012));
  EXPECT_TRUE(tracker.OnProbe(3005));
}

TEST(PageReadingTest, GrowingTextIsReadAfterTwelveProbes) {
  TextSettleTracker tracker;
  int64_t length = 100;
  int probes = 0;
  bool read = false;
  while (!read && probes < 30) {
    read = tracker.OnProbe(length);
    length *= 2;
    ++probes;
  }
  EXPECT_TRUE(read);
  EXPECT_EQ(12, probes);
}

TEST(PageReadingTest, EmptyPageIsReadAfterTwelveProbes) {
  TextSettleTracker tracker;
  EXPECT_EQ(12, ProbesUntilRead(tracker, 0, 30));
}

TEST(PageReadingTest, LoadingDocumentDoesNotUseUpTheBudget) {
  TextSettleTracker tracker;
  for (int i = 0; i < 10; ++i) {
    EXPECT_FALSE(tracker.OnProbe(-1));
  }
  // Once it's there, it settles as usual.
  EXPECT_EQ(3, ProbesUntilRead(tracker, 5000, 20));
}

TEST(PageReadingTest, DocumentThatNeverLoadsIsReadEventually) {
  TextSettleTracker tracker;
  EXPECT_EQ(25, ProbesUntilRead(tracker, -1, 40));
}

TEST(PageReadingTest, TextAtTheCapIsReadAtOnce) {
  TextSettleTracker tracker;
  EXPECT_TRUE(tracker.OnProbe(200000));
}

TEST(PageReadingTest, ProbeResultsOfEveryType) {
  TextSettleTracker tracker;
  EXPECT_FALSE(tracker.OnProbe(base::Value(5000)));
  EXPECT_FALSE(tracker.OnProbe(base::Value(5000.0)));
  EXPECT_TRUE(tracker.OnProbe(base::Value(5000)));

  // Anything else means the document isn't ready.
  TextSettleTracker other;
  EXPECT_FALSE(other.OnProbe(base::Value("5000")));
  EXPECT_FALSE(other.OnProbe(base::Value()));
  EXPECT_EQ(3, ProbesUntilRead(other, 5000, 20));
}

}  // namespace
}  // namespace rag_ingestion
