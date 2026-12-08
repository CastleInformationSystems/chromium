// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/rag_ingestion/core/detection_caches.h"

#include "base/test/simple_test_tick_clock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace rag_ingestion {
namespace {

TEST(VerdictCacheTest, RemembersVerdictsForTenMinutes) {
  base::SimpleTestTickClock clock;
  VerdictCache cache(&clock);
  const GURL inbox("https://mail.example/inbox");
  const GURL article("https://news.example/article");

  cache.Put(inbox, Verdict::kAuthenticated);
  cache.Put(article, Verdict::kPublic);
  EXPECT_EQ(Verdict::kAuthenticated, cache.Get(inbox));
  EXPECT_EQ(Verdict::kPublic, cache.Get(article));

  clock.Advance(VerdictCache::kDuration - base::Seconds(1));
  EXPECT_EQ(Verdict::kPublic, cache.Get(article));
  clock.Advance(base::Seconds(1));
  EXPECT_EQ(std::nullopt, cache.Get(article));
  EXPECT_EQ(std::nullopt, cache.Get(inbox));
}

TEST(VerdictCacheTest, IgnoresTheFragment) {
  VerdictCache cache;
  cache.Put(GURL("https://news.example/article#comments"), Verdict::kPublic);
  EXPECT_EQ(Verdict::kPublic, cache.Get(GURL("https://news.example/article")));
  EXPECT_EQ(Verdict::kPublic,
            cache.Get(GURL("https://news.example/article#top")));
  EXPECT_EQ(std::nullopt,
            cache.Get(GURL("https://news.example/article?page=2")));
}

TEST(VerdictCacheTest, KeepsOnlyCacheableVerdicts) {
  VerdictCache cache;
  const GURL url("https://news.example/challenge");
  cache.Put(url, Verdict::kInconclusive);
  EXPECT_EQ(std::nullopt, cache.Get(url));
  cache.Put(url, Verdict::kNotContent);
  EXPECT_EQ(std::nullopt, cache.Get(url));
}

TEST(VerdictCacheTest, Forgets) {
  VerdictCache cache;
  const GURL url("https://mail.example/inbox");
  cache.Put(url, Verdict::kAuthenticated);
  cache.Forget(url);
  EXPECT_EQ(std::nullopt, cache.Get(url));
  cache.Forget(url);  // Forgetting twice is fine.
}

TEST(RecentIngestionsTest, SkipsUnchangedPagesForAnHour) {
  base::SimpleTestTickClock clock;
  RecentIngestions recent(&clock);
  const GURL url("https://mail.example/inbox");

  EXPECT_TRUE(recent.Record(url, "Inbox: 3 new"));
  EXPECT_FALSE(recent.Record(url, "Inbox: 3 new"));
  EXPECT_FALSE(recent.Record(GURL("https://mail.example/inbox#m1"),
                             "Inbox: 3 new"));
  // A changed page, or the same text elsewhere, is new.
  EXPECT_TRUE(recent.Record(url, "Inbox: 4 new"));
  EXPECT_TRUE(recent.Record(GURL("https://mail.example/sent"), "Inbox: 3 new"));

  clock.Advance(RecentIngestions::kDuration);
  EXPECT_TRUE(recent.Record(url, "Inbox: 3 new"));
}

}  // namespace
}  // namespace rag_ingestion
