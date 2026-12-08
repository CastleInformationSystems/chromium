// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/rag_ingestion/core/detection_caches.h"

#include <utility>

#include "base/hash/hash.h"
#include "base/strings/strcat.h"

namespace rag_ingestion {

namespace {

std::string VerdictKey(const GURL& url) {
  return url.GetWithoutRef().spec();
}

}  // namespace

VerdictCache::VerdictCache(const base::TickClock* clock)
    : clock_(clock), entries_(kMaxEntries) {}

VerdictCache::~VerdictCache() = default;

std::optional<Verdict> VerdictCache::Get(const GURL& url) {
  auto it = entries_.Get(VerdictKey(url));
  if (it == entries_.end()) {
    return std::nullopt;
  }
  if (clock_->NowTicks() - it->second.time >= kDuration) {
    entries_.Erase(it);
    return std::nullopt;
  }
  return it->second.verdict;
}

void VerdictCache::Put(const GURL& url, Verdict verdict) {
  if (!IsCacheableVerdict(verdict)) {
    return;
  }
  entries_.Put(VerdictKey(url), Entry{verdict, clock_->NowTicks()});
}

void VerdictCache::Forget(const GURL& url) {
  auto it = entries_.Peek(VerdictKey(url));
  if (it != entries_.end()) {
    entries_.Erase(it);
  }
}

RecentIngestions::RecentIngestions(const base::TickClock* clock)
    : clock_(clock), entries_(kMaxEntries) {}

RecentIngestions::~RecentIngestions() = default;

bool RecentIngestions::Record(const GURL& url, std::string_view text) {
  size_t key =
      base::FastHash(base::StrCat({url.GetWithoutRef().spec(), "\n", text}));
  base::TimeTicks now = clock_->NowTicks();
  auto it = entries_.Get(key);
  bool is_new = it == entries_.end() || now - it->second >= kDuration;
  entries_.Put(key, std::move(now));
  return is_new;
}

}  // namespace rag_ingestion
