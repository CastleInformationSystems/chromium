// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/jatter/core/jatter_query_classifier.h"

#include <ostream>
#include <string_view>

#include "base/strings/utf_string_conversions.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace jatter {

using Label = JatterQueryClassifier::Label;
using Reason = JatterQueryClassifier::Reason;
using InputKind = JatterQueryClassifier::InputKind;
using Result = JatterQueryClassifier::Result;

namespace {

std::string_view ReasonName(Reason reason) {
  switch (reason) {
    case Reason::kEmpty:
      return "kEmpty";
    case Reason::kUrlInput:
      return "kUrlInput";
    case Reason::kHostnameLike:
      return "kHostnameLike";
    case Reason::kQuestionMark:
      return "kQuestionMark";
    case Reason::kQuestionWord:
      return "kQuestionWord";
    case Reason::kAuxiliaryVerb:
      return "kAuxiliaryVerb";
    case Reason::kTaskPhrase:
      return "kTaskPhrase";
    case Reason::kLongInput:
      return "kLongInput";
    case Reason::kShortInput:
      return "kShortInput";
  }
}

}  // namespace

// So that failures show names rather than numbers.
void PrintTo(const Result& result, std::ostream* os) {
  *os << (result.label == Label::kQuestionOrTask ? "{kQuestionOrTask, "
                                                 : "{kSearchOrNavigation, ")
      << ReasonName(result.reason) << "}";
}

namespace {

struct ClassifierCase {
  std::u16string_view text;
  InputKind input_kind;
  Result expected;
};

constexpr Result kQuestionWord = {Label::kQuestionOrTask, Reason::kQuestionWord};
constexpr Result kAuxiliaryVerb = {Label::kQuestionOrTask,
                                   Reason::kAuxiliaryVerb};
constexpr Result kQuestionMark = {Label::kQuestionOrTask, Reason::kQuestionMark};
constexpr Result kTaskPhrase = {Label::kQuestionOrTask, Reason::kTaskPhrase};
constexpr Result kLongInput = {Label::kQuestionOrTask, Reason::kLongInput};
constexpr Result kShortInput = {Label::kSearchOrNavigation,
                                Reason::kShortInput};
constexpr Result kUrlInput = {Label::kSearchOrNavigation, Reason::kUrlInput};
constexpr Result kHostnameLike = {Label::kSearchOrNavigation,
                                  Reason::kHostnameLike};
constexpr Result kEmpty = {Label::kSearchOrNavigation, Reason::kEmpty};

constexpr InputKind kQuery = InputKind::kQuery;
constexpr InputKind kUnknown = InputKind::kUnknown;
constexpr InputKind kUrl = InputKind::kUrl;

void ExpectClassifications(const JatterQueryClassifier& classifier,
                           base::span<const ClassifierCase> cases) {
  for (const ClassifierCase& test_case : cases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test_case.text));
    EXPECT_EQ(classifier.Classify(test_case.text, test_case.input_kind),
              test_case.expected);
  }
}

class JatterQueryClassifierTest : public testing::Test {
 protected:
  const JatterQueryClassifier classifier_{
      JatterQueryClassifier::RulesForLocale("en-US")};
};

TEST_F(JatterQueryClassifierTest, QuestionWords) {
  constexpr ClassifierCase kCases[] = {
      {u"why is the sky blue", kQuery, kQuestionWord},
      {u"How do magnets work", kQuery, kQuestionWord},
      {u"WHO won the game", kQuery, kQuestionWord},
      {u"which laptop", kQuery, kQuestionWord},
      // Contractions, straight and curly, and the apostrophe-less spelling.
      {u"what's the weather in paris", kQuery, kQuestionWord},
      {u"what’s up", kQuery, kQuestionWord},
      {u"whats the time in tokyo", kQuery, kQuestionWord},
      {u"how'd they do it", kQuery, kQuestionWord},
      // A question word on its own is a search (the band, the word).
      {u"who", kQuery, kShortInput},
      {u"how", kQuery, kShortInput},
      // A question word inside the text doesn't count.
      {u"pizza how", kQuery, kShortInput},
  };
  ExpectClassifications(classifier_, kCases);
}

TEST_F(JatterQueryClassifierTest, AuxiliaryVerbs) {
  constexpr ClassifierCase kCases[] = {
      {u"can dogs eat grapes", kQuery, kAuxiliaryVerb},
      {u"is it raining", kQuery, kAuxiliaryVerb},
      {u"Does it rain today", kQuery, kAuxiliaryVerb},
      {u"isn't it obvious", kQuery, kAuxiliaryVerb},
      {u"don’t starve together", kQuery, kAuxiliaryVerb},
      // Fewer than two words after the verb: a search.
      {u"can opener", kQuery, kShortInput},
      {u"does it", kQuery, kShortInput},
      {u"is", kQuery, kShortInput},
      // Left out on purpose: they start names and noun phrases.
      {u"will smith movies", kQuery, kShortInput},
      {u"may bank holiday", kQuery, kShortInput},
  };
  ExpectClassifications(classifier_, kCases);
}

TEST_F(JatterQueryClassifierTest, QuestionMarks) {
  constexpr ClassifierCase kCases[] = {
      {u"weather?", kQuery, kQuestionMark},
      {u"weather ?", kQuery, kQuestionMark},
      {u"\"really?\"", kQuery, kQuestionMark},
      {u"(why?)", kQuery, kQuestionMark},
      // Spanish, fullwidth (CJK) and Arabic question marks.
      {u"¿qué hora es?", kQuery, kQuestionMark},
      {u"天気？", kQuery, kQuestionMark},
      {u"ما هذا؟", kQuery, kQuestionMark},
      {u"\U0001F355?", kQuery, kQuestionMark},
      // Before task phrases and word counts.
      {u"help me?", kQuery, kQuestionMark},
      // A ? that doesn't end the text doesn't count.
      {u"?? pizza", kQuery, kShortInput},
  };
  ExpectClassifications(classifier_, kCases);
}

TEST_F(JatterQueryClassifierTest, TaskPhrases) {
  constexpr ClassifierCase kCases[] = {
      {u"help me plan a trip", kQuery, kTaskPhrase},
      {u"compare iphone and pixel", kQuery, kTaskPhrase},
      {u"explain quantum computing", kQuery, kTaskPhrase},
      {u"Summarize: this article", kQuery, kTaskPhrase},
      {u"write a haiku", kQuery, kTaskPhrase},
      {u"plan my week", kQuery, kTaskPhrase},
      {u"show me how to tie a tie", kQuery, kTaskPhrase},
      // Politeness words before the phrase are skipped.
      {u"please explain recursion", kQuery, kTaskPhrase},
      {u"Please, write a poem", kQuery, kTaskPhrase},
      {u"pls how do i reset my router", kQuery, kQuestionWord},
      // The phrase alone, or as part of a longer word, isn't a task.
      {u"help me", kQuery, kShortInput},
      {u"explain", kQuery, kShortInput},
      {u"planet earth", kQuery, kShortInput},
      {u"writer's block", kQuery, kShortInput},
      // A phrase inside the text doesn't count.
      {u"how to help me", kQuery, kQuestionWord},
      {u"songs that explain", kQuery, kShortInput},
  };
  ExpectClassifications(classifier_, kCases);
}

TEST_F(JatterQueryClassifierTest, WordCount) {
  constexpr ClassifierCase kCases[] = {
      {u"one two three four five", kQuery, kShortInput},
      {u"one two three four five six", kQuery, kLongInput},
      {u"best pizza places near union square nyc", kQuery, kLongInput},
      // Words are separated by any whitespace, including the ideographic space.
      {u"one\ttwo\nthree　four  five   six", kQuery, kLongInput},
      // Other languages have no question words yet, only the word count.
      {u"pourquoi le ciel est bleu", kQuery, kShortInput},
      {u"pourquoi le ciel est-il bleu aujourd'hui", kQuery, kLongInput},
  };
  ExpectClassifications(classifier_, kCases);
}

TEST_F(JatterQueryClassifierTest, SearchesAndKeywords) {
  constexpr ClassifierCase kCases[] = {
      {u"weather", kQuery, kShortInput},
      {u"pizza near me", kUnknown, kShortInput},
      {u"jatter", kUnknown, kShortInput},
      {u"\U0001F355 near me", kQuery, kShortInput},
      {u"@history", kUnknown, kShortInput},
  };
  ExpectClassifications(classifier_, kCases);
}

TEST_F(JatterQueryClassifierTest, UrlsAndHostnames) {
  constexpr ClassifierCase kCases[] = {
      // What the omnibox parses as a URL is never a question, whatever its
      // words.
      {u"how.com", kUrl, kUrlInput},
      {u"why.is", kUrl, kUrlInput},
      {u"example.com/what", kUrl, kUrlInput},
      {u"https://example.com/why?", kUrl, kUrlInput},
      {u"what is example.com", kUrl, kUrlInput},
      // A single word that looks like a host, path or file, even if the
      // omnibox isn't sure.
      {u"how.com", kUnknown, kHostnameLike},
      {u"localhost:3000", kUnknown, kHostnameLike},
      {u"node.js", kQuery, kHostnameLike},
      {u"src/main.cc", kQuery, kHostnameLike},
      {u"how.com?", kUnknown, kHostnameLike},
      // A host inside a question doesn't make it a navigation.
      {u"what is example.com", kQuery, kQuestionWord},
      {u"what is example.com", kUnknown, kQuestionWord},
      {u"is example.com down", kQuery, kAuxiliaryVerb},
  };
  ExpectClassifications(classifier_, kCases);
}

TEST_F(JatterQueryClassifierTest, EmptyAndWhitespace) {
  constexpr ClassifierCase kCases[] = {
      {u"", kQuery, kEmpty},
      {u"   ", kUnknown, kEmpty},
      {u"　\t\n", kQuery, kEmpty},
      {u"", kUrl, kEmpty},
      {u"  why is the sky blue  ", kQuery, kQuestionWord},
      {u"\twhy　is\nit", kQuery, kQuestionWord},
  };
  ExpectClassifications(classifier_, kCases);
}

TEST(JatterQueryClassifierRulesTest, EveryLocaleGetsEnglishForNow) {
  const QueryClassifierRules& english =
      JatterQueryClassifier::RulesForLocale("en-US");
  EXPECT_EQ(&JatterQueryClassifier::RulesForLocale("en"), &english);
  EXPECT_EQ(&JatterQueryClassifier::RulesForLocale("fr-FR"), &english);
  EXPECT_EQ(&JatterQueryClassifier::RulesForLocale(""), &english);
}

// The rules are data: another language, or tuned thresholds, need no change to
// the classifier.
constexpr std::u16string_view kGermanQuestionWords[] = {u"warum", u"wie"};
constexpr std::u16string_view kGermanAuxiliaryVerbs[] = {u"ist"};
constexpr std::u16string_view kGermanTaskPhrases[] = {u"erkläre"};
constexpr std::u16string_view kGermanFillers[] = {u"bitte"};

TEST(JatterQueryClassifierRulesTest, UsesTheGivenRules) {
  constexpr QueryClassifierRules kGerman = {
      .question_words = kGermanQuestionWords,
      .min_words_after_question_word = 1,
      .auxiliary_verbs = kGermanAuxiliaryVerbs,
      .min_words_after_auxiliary_verb = 2,
      .task_phrases = kGermanTaskPhrases,
      .leading_fillers = kGermanFillers,
      .min_words_for_long_input = 4,
  };
  const JatterQueryClassifier classifier(kGerman);
  constexpr ClassifierCase kCases[] = {
      {u"Warum ist der Himmel blau", kQuery, kQuestionWord},
      {u"ist es kalt", kQuery, kAuxiliaryVerb},
      {u"bitte ERKLÄRE Rekursion", kQuery, kTaskPhrase},
      {u"why is the sky blue", kQuery, kLongInput},
      {u"why is it", kQuery, kShortInput},
      {u"wetter berlin", kQuery, kShortInput},
  };
  ExpectClassifications(classifier, kCases);
}

}  // namespace
}  // namespace jatter
