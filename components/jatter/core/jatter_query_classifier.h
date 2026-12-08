// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_JATTER_CORE_JATTER_QUERY_CLASSIFIER_H_
#define COMPONENTS_JATTER_CORE_JATTER_QUERY_CLASSIFIER_H_

#include <cstddef>
#include <string_view>

#include "base/containers/span.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "base/memory/raw_ref.h"

namespace jatter {

// The words and thresholds a JatterQueryClassifier uses for one language.
// Entries are lowercase and use straight apostrophes. Every instance is
// statically allocated at namespace scope, so the spans can't dangle; that is
// why they aren't raw_spans.
struct QueryClassifierRules {
  // Words that open a question ("what", "how"). They count only when at least
  // `min_words_after_question_word` words follow, so that a bare "who" (the
  // band) stays a search.
  RAW_PTR_EXCLUSION base::span<const std::u16string_view> question_words;
  size_t min_words_after_question_word = 1;

  // Verbs that open a yes/no question ("is", "can", "does"). They also start
  // many searches ("can opener"), so they need more words after them.
  RAW_PTR_EXCLUSION base::span<const std::u16string_view> auxiliary_verbs;
  size_t min_words_after_auxiliary_verb = 2;

  // Phrases, at the start of the text, that ask for a task ("help me",
  // "summarize"). They count only when at least one word follows.
  RAW_PTR_EXCLUSION base::span<const std::u16string_view> task_phrases;

  // Words skipped at the start before the above are looked for ("please").
  RAW_PTR_EXCLUSION base::span<const std::u16string_view> leading_fillers;

  // Text of at least this many words reads as a question or a task.
  size_t min_words_for_long_input = 6;
};

// Tells whether text typed in the omnibox reads like something to ask Jatter
// (a question or a task) or like a search or a navigation. Deterministic and
// on-device: no network, no model, and it neither logs nor keeps the text.
//
// All rules live in this class and in the word lists of
// jatter_query_classifier.cc, so that they can be tuned in one place.
class JatterQueryClassifier {
 public:
  enum class Label {
    kQuestionOrTask,
    kSearchOrNavigation,
  };

  // The rule that decided the label, in the order the rules are tried. For
  // tests and tuning; never log it together with the text.
  enum class Reason {
    kEmpty,
    kUrlInput,
    kHostnameLike,
    kQuestionMark,
    kQuestionWord,
    kAuxiliaryVerb,
    kTaskPhrase,
    kLongInput,
    kShortInput,
  };

  struct Result {
    Label label;
    Reason reason;

    friend bool operator==(const Result&, const Result&) = default;
  };

  // What the omnibox's own parser made of the text (AutocompleteInput::type()).
  // It is passed in so that these rules don't depend on the omnibox, and so
  // that what counts as a URL ("how.com") is exactly what the omnibox
  // navigates to.
  enum class InputKind {
    kUnknown,
    kQuery,
    kUrl,
  };

  // The rules for `locale` (a locale such as "en-US"). Only English rules
  // exist so far, and every locale gets them. Add other languages here.
  static const QueryClassifierRules& RulesForLocale(std::string_view locale);

  explicit JatterQueryClassifier(const QueryClassifierRules& rules);

  JatterQueryClassifier(const JatterQueryClassifier&) = delete;
  JatterQueryClassifier& operator=(const JatterQueryClassifier&) = delete;

  Result Classify(std::u16string_view text, InputKind input_kind) const;

 private:
  const raw_ref<const QueryClassifierRules> rules_;
};

}  // namespace jatter

#endif  // COMPONENTS_JATTER_CORE_JATTER_QUERY_CLASSIFIER_H_
