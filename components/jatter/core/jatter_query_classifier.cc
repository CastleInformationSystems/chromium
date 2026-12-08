// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/jatter/core/jatter_query_classifier.h"

#include <algorithm>
#include <string>
#include <vector>

#include "base/i18n/case_conversion.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"

namespace jatter {

namespace {

// English. To add a language, add its lists and rules next to these and return
// them from RulesForLocale().
//
// A wrong "question or task" costs more than a missed one: in the omnibox's
// Auto mode it sends Enter to Jatter instead of a search, whereas a missed
// question still shows Ask Jatter right next to the search row. So words that
// often start names and noun phrases ("will", "may", "must", "am") are left
// out.

constexpr std::u16string_view kEnglishQuestionWords[] = {
    u"who",  u"whom",   u"whose", u"what",  u"which", u"when", u"where",
    u"why",  u"how",    u"whats", u"hows",  u"wheres", u"whos",
};

constexpr std::u16string_view kEnglishAuxiliaryVerbs[] = {
    u"is",       u"are",      u"was",       u"were",     u"do",
    u"does",     u"did",      u"has",       u"have",     u"can",
    u"could",    u"should",   u"would",     u"isn't",    u"aren't",
    u"wasn't",   u"weren't",  u"don't",     u"doesn't",  u"didn't",
    u"hasn't",   u"haven't",  u"can't",     u"couldn't", u"shouldn't",
    u"wouldn't", u"won't",    u"isnt",      u"dont",     u"doesnt",
    u"cant",
};

constexpr std::u16string_view kEnglishTaskPhrases[] = {
    u"help me",    u"compare",     u"explain",   u"summarize", u"summarise",
    u"write",      u"rewrite",     u"draft",     u"plan",      u"translate",
    u"tell me",    u"teach me",    u"show me how", u"give me", u"brainstorm",
    u"proofread",  u"recommend",   u"suggest",
};

constexpr std::u16string_view kEnglishLeadingFillers[] = {
    u"please",
    u"pls",
    u"plz",
    u"kindly",
};

constexpr QueryClassifierRules kEnglishRules = {
    .question_words = kEnglishQuestionWords,
    .min_words_after_question_word = 1,
    .auxiliary_verbs = kEnglishAuxiliaryVerbs,
    .min_words_after_auxiliary_verb = 2,
    .task_phrases = kEnglishTaskPhrases,
    .leading_fillers = kEnglishLeadingFillers,
    .min_words_for_long_input = 6,
};

// Language-independent.

// Question marks: ASCII, fullwidth (CJK) and Arabic.
constexpr std::u16string_view kQuestionMarks = u"?？؟";

// Trimmed from both ends of a word before it is looked up.
constexpr std::u16string_view kWordPunctuation =
    u"\"'()[]{}<>,.;:!«»¿¡“”";

// Trimmed from the end of the text before looking for a question mark.
constexpr std::u16string_view kClosingPunctuation = u"\"')]}»”";

// Characters that, in a single-word text, mark a hostname, URL or file name
// rather than a word.
constexpr std::u16string_view kHostnameCharacters = u"./:";

// Contraction endings dropped from the first word ("what's" -> "what").
// Negations ("isn't") are listed whole instead.
constexpr std::u16string_view kContractionSuffixes[] = {
    u"'s", u"'re", u"'ll", u"'d", u"'ve",
};

bool Contains(base::span<const std::u16string_view> list,
              std::u16string_view word) {
  return std::ranges::find(list, word) != list.end();
}

std::u16string_view StripPunctuation(std::u16string_view word) {
  return base::TrimString(word, kWordPunctuation, base::TRIM_ALL);
}

std::u16string_view WithoutContraction(std::u16string_view word) {
  for (std::u16string_view suffix : kContractionSuffixes) {
    if (word.size() > suffix.size() && word.ends_with(suffix)) {
      return word.substr(0, word.size() - suffix.size());
    }
  }
  return word;
}

bool EndsWithQuestionMark(std::u16string_view text) {
  text = base::TrimString(text, kClosingPunctuation, base::TRIM_TRAILING);
  return !text.empty() &&
         kQuestionMarks.find(text.back()) != std::u16string_view::npos;
}

// Whether `words` starts with `phrase` and has at least one word after it.
bool StartsWithPhrase(base::span<const std::u16string_view> words,
                      std::u16string_view phrase) {
  std::vector<std::u16string_view> phrase_words = base::SplitStringPiece(
      phrase, u" ", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (words.size() <= phrase_words.size()) {
    return false;
  }
  for (size_t i = 0; i < phrase_words.size(); ++i) {
    if (StripPunctuation(words[i]) != phrase_words[i]) {
      return false;
    }
  }
  return true;
}

}  // namespace

// static
const QueryClassifierRules& JatterQueryClassifier::RulesForLocale(
    std::string_view locale) {
  return kEnglishRules;
}

JatterQueryClassifier::JatterQueryClassifier(const QueryClassifierRules& rules)
    : rules_(rules) {}

JatterQueryClassifier::Result JatterQueryClassifier::Classify(
    std::u16string_view text,
    InputKind input_kind) const {
  text = base::TrimWhitespace(text, base::TRIM_ALL);
  if (text.empty()) {
    return {Label::kSearchOrNavigation, Reason::kEmpty};
  }
  if (input_kind == InputKind::kUrl) {
    return {Label::kSearchOrNavigation, Reason::kUrlInput};
  }

  std::u16string lower = base::i18n::ToLower(text);
  std::ranges::replace(lower, u'’', u'\'');
  std::ranges::replace(lower, u'‘', u'\'');
  const std::vector<std::u16string_view> words = base::SplitStringPiece(
      lower, base::kWhitespaceUTF16, base::TRIM_WHITESPACE,
      base::SPLIT_WANT_NONEMPTY);

  if (words.size() == 1 &&
      words[0].find_first_of(kHostnameCharacters) != std::u16string_view::npos) {
    return {Label::kSearchOrNavigation, Reason::kHostnameLike};
  }

  if (EndsWithQuestionMark(lower)) {
    return {Label::kQuestionOrTask, Reason::kQuestionMark};
  }

  base::span<const std::u16string_view> rest(words);
  while (!rest.empty() &&
         Contains(rules_->leading_fillers, StripPunctuation(rest.front()))) {
    rest = rest.subspan(1u);
  }
  if (!rest.empty()) {
    const std::u16string_view first =
        WithoutContraction(StripPunctuation(rest.front()));
    const size_t words_after_first = rest.size() - 1;
    if (Contains(rules_->question_words, first) &&
        words_after_first >= rules_->min_words_after_question_word) {
      return {Label::kQuestionOrTask, Reason::kQuestionWord};
    }
    if (Contains(rules_->auxiliary_verbs, first) &&
        words_after_first >= rules_->min_words_after_auxiliary_verb) {
      return {Label::kQuestionOrTask, Reason::kAuxiliaryVerb};
    }
    for (std::u16string_view phrase : rules_->task_phrases) {
      if (StartsWithPhrase(rest, phrase)) {
        return {Label::kQuestionOrTask, Reason::kTaskPhrase};
      }
    }
  }

  if (words.size() >= rules_->min_words_for_long_input) {
    return {Label::kQuestionOrTask, Reason::kLongInput};
  }
  return {Label::kSearchOrNavigation, Reason::kShortInput};
}

}  // namespace jatter
