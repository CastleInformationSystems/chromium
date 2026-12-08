// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_RAG_INGESTION_CORE_PAGE_READING_H_
#define COMPONENTS_RAG_INGESTION_CORE_PAGE_READING_H_

#include <cstdint>

#include "base/time/time.h"
#include "base/values.h"
#include "components/rag_ingestion/core/auth_wall_classifier.h"

// How every platform reads a page for the classifier, so that the same page
// reads the same in the user's tab and in the anonymous copy, on desktop,
// Android and iOS. Each platform runs these scripts in an isolated world and
// feeds the results back here; it decides only how to run them.
namespace rag_ingestion {

// Returns the length of the document's text, or -1 while the document is
// still loading. Cheap: textContent needs no layout. Blind to scripts and
// styles, so that an app shell with a large inline script but nothing
// rendered yet doesn't look settled.
extern const char16_t kProbeScript[];

// Reads the page once: {text: innerText, pw: whether a password field is
// visible, links: [{h: href, t: text}] for elements that might sign in or
// out}. innerText gives the text as rendered. The links are matched loosely
// here; the classifier judges them.
extern const char16_t kExtractScript[];

// Turns kExtractScript's result into PageSignals. Anything malformed reads
// as empty.
PageSignals ParsePageSignals(const base::Value& result);

// Decides when a page's text has stopped changing, from the lengths that
// kProbeScript returns, kProbeInterval apart.
class TextSettleTracker {
 public:
  static constexpr base::TimeDelta kProbeInterval = base::Milliseconds(400);

  TextSettleTracker();
  TextSettleTracker(const TextSettleTracker&) = delete;
  TextSettleTracker& operator=(const TextSettleTracker&) = delete;
  ~TextSettleTracker();

  // Records one probe's result: a length, or a negative number (or a
  // non-number) while the document is still loading. Returns true when the
  // page should be read now; otherwise probe again after kProbeInterval.
  bool OnProbe(const base::Value& result);
  bool OnProbe(int64_t length);

 private:
  int probes_ = 0;
  int ready_probes_ = 0;
  int stable_probes_ = 0;
  int64_t last_length_ = -1;
};

}  // namespace rag_ingestion

#endif  // COMPONENTS_RAG_INGESTION_CORE_PAGE_READING_H_
