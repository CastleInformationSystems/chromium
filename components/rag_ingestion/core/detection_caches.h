// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_RAG_INGESTION_CORE_DETECTION_CACHES_H_
#define COMPONENTS_RAG_INGESTION_CORE_DETECTION_CACHES_H_

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "base/containers/lru_cache.h"
#include "base/memory/raw_ptr.h"
#include "base/time/default_tick_clock.h"
#include "base/time/tick_clock.h"
#include "base/time/time.h"
#include "components/rag_ingestion/core/auth_wall_classifier.h"
#include "url/gurl.h"

// What each platform's RagIngestionService remembers between checks, so that
// all platforms reuse answers for the same time.
namespace rag_ingestion {

// How long the backend's answer about a site is reused. Short for "allowed",
// so that turning learning off in the web app stops uploads within a minute.
// "Undecided" isn't reused: right after the user allows a site, the backend
// may not have recorded it yet.
inline constexpr base::TimeDelta kAllowedPermissionCacheDuration =
    base::Minutes(1);
inline constexpr base::TimeDelta kBlockedPermissionCacheDuration =
    base::Minutes(5);
// How old an answer may be and still stand in when the backend is down.
inline constexpr base::TimeDelta kMaxStalePermissionAge = base::Hours(1);

// Recent verdicts, by URL without its fragment, shared by a profile's tabs.
// Holds only verdicts that IsCacheableVerdict() allows.
class VerdictCache {
 public:
  static constexpr base::TimeDelta kDuration = base::Minutes(10);
  static constexpr size_t kMaxEntries = 1000;

  explicit VerdictCache(
      const base::TickClock* clock = base::DefaultTickClock::GetInstance());
  VerdictCache(const VerdictCache&) = delete;
  VerdictCache& operator=(const VerdictCache&) = delete;
  ~VerdictCache();

  std::optional<Verdict> Get(const GURL& url);
  void Put(const GURL& url, Verdict verdict);
  void Forget(const GURL& url);

 private:
  struct Entry {
    Verdict verdict;
    base::TimeTicks time;
  };

  raw_ptr<const base::TickClock> clock_;
  base::LRUCache<std::string, Entry> entries_;
};

// Pages uploaded lately, so that one viewed again unchanged isn't uploaded
// again.
class RecentIngestions {
 public:
  static constexpr base::TimeDelta kDuration = base::Hours(1);
  static constexpr size_t kMaxEntries = 500;

  explicit RecentIngestions(
      const base::TickClock* clock = base::DefaultTickClock::GetInstance());
  RecentIngestions(const RecentIngestions&) = delete;
  RecentIngestions& operator=(const RecentIngestions&) = delete;
  ~RecentIngestions();

  // Records an upload of `text` from `url`. Returns false if the same text
  // from the same URL was recorded in the last kDuration.
  bool Record(const GURL& url, std::string_view text);

 private:
  raw_ptr<const base::TickClock> clock_;
  base::LRUCache<size_t, base::TimeTicks> entries_;
};

}  // namespace rag_ingestion

#endif  // COMPONENTS_RAG_INGESTION_CORE_DETECTION_CACHES_H_
