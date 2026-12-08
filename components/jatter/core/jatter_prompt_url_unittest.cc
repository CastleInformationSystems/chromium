// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/jatter/core/jatter_prompt_url.h"

#include <string>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "net/base/url_util.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace jatter {
namespace {

// The prompt the web app reads from `url`'s "q" parameter.
std::string PromptOf(const GURL& url) {
  std::string prompt;
  EXPECT_TRUE(net::GetValueForKeyInQuery(url, "q", &prompt)) << url;
  return prompt;
}

std::string AppUrl(std::string_view path_and_query) {
  return base::StrCat({"https://", kWebAppHost, path_and_query});
}

TEST(JatterPromptUrlTest, AppUrlsAreValid) {
  ASSERT_FALSE(kWebAppHost.empty());
  EXPECT_EQ(GURL(kWebAppUrl).host(), kWebAppHost);
  EXPECT_EQ(GURL(kWebAppUrl).spec(), kWebAppUrl);
  EXPECT_EQ(kPromptUrlTemplate, AppUrl("/prompt?q={searchTerms}"));
  // Static data, such as the @jatter starter pack engine, reads them as C
  // strings.
  EXPECT_EQ(std::string_view(kWebAppUrl.data()), kWebAppUrl);
  EXPECT_EQ(std::string_view(kPromptUrlTemplate.data()), kPromptUrlTemplate);
}

TEST(JatterPromptUrlTest, BuildsPromptUrl) {
  const GURL url = BuildPromptUrl(u"why is the sky blue");

  ASSERT_TRUE(url.is_valid());
  EXPECT_EQ(url.spec(), AppUrl("/prompt?q=why+is+the+sky+blue"));
  EXPECT_TRUE(IsPromptUrl(url));
}

TEST(JatterPromptUrlTest, EscapesQueryCharacters) {
  struct {
    std::u16string_view prompt;
    std::string_view expected_query;
  } cases[] = {
      // A literal % must reach the web app as %25.
      {u"what is 15% of 200", "q=what+is+15%25+of+200"},
      // Characters that would end or split the q parameter.
      {u"a&b=c+d", "q=a%26b%3Dc%2Bd"},
      {u"c++ vs rust", "q=c%2B%2B+vs+rust"},
      {u"#1 song?", "q=%231+song%3F"},
      {u"/path?x=1", "q=%2Fpath%3Fx%3D1"},
      // Non-ASCII text is UTF-8, percent-encoded.
      {u"¿Qué es?", "q=%C2%BFQu%C3%A9+es%3F"},
      {u"\U0001F355 near me", "q=%F0%9F%8D%95+near+me"},
  };
  for (const auto& test_case : cases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test_case.prompt));
    const GURL url = BuildPromptUrl(test_case.prompt);
    EXPECT_EQ(url.query(), test_case.expected_query);
    EXPECT_EQ(PromptOf(url), base::UTF16ToUTF8(test_case.prompt));
  }
}

TEST(JatterPromptUrlTest, TrimsSurroundingWhitespace) {
  EXPECT_EQ(BuildPromptUrl(u"  hi there \n\t").query(), "q=hi+there");
  EXPECT_EQ(BuildPromptUrl(u"　hi　").query(), "q=hi");
}

TEST(JatterPromptUrlTest, EmptyPromptGivesEmptyUrl) {
  for (std::u16string_view prompt : {u"", u"   ", u"\n\t", u"　"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(prompt));
    EXPECT_TRUE(BuildPromptUrl(prompt).is_empty());
  }
}

TEST(JatterPromptUrlTest, KeepsPromptOfMaxLength) {
  const std::u16string prompt(kMaxPromptLength, u'a');
  EXPECT_EQ(PromptOf(BuildPromptUrl(prompt)), std::string(kMaxPromptLength, 'a'));
}

TEST(JatterPromptUrlTest, CutsLongPromptBeforeEscaping) {
  EXPECT_EQ(PromptOf(BuildPromptUrl(std::u16string(kMaxPromptLength + 1, u'a'))),
            std::string(kMaxPromptLength, 'a'));

  // Each % becomes three characters once escaped. The cut is on the text, so
  // all 512 survive whole instead of the escaped text being cut mid-sequence.
  std::string expected_query = "q=";
  for (size_t i = 0; i < kMaxPromptLength; ++i) {
    expected_query += "%25";
  }
  EXPECT_EQ(BuildPromptUrl(std::u16string(600, u'%')).query(), expected_query);
}

TEST(JatterPromptUrlTest, DoesNotSplitCharacterAtCut) {
  // The emoji is two UTF-16 code units, at positions 511 and 512: cutting at
  // 512 would keep only its first half, so it goes entirely.
  const std::u16string split_at_cut =
      std::u16string(kMaxPromptLength - 1, u'a') + u"\U0001F355";
  EXPECT_EQ(PromptOf(BuildPromptUrl(split_at_cut)),
            std::string(kMaxPromptLength - 1, 'a'));

  // Here the emoji ends exactly at the limit, so it stays.
  const std::u16string ends_at_limit =
      std::u16string(kMaxPromptLength - 2, u'a') + u"\U0001F355";
  EXPECT_EQ(PromptOf(BuildPromptUrl(ends_at_limit)),
            std::string(kMaxPromptLength - 2, 'a') + "\U0001F355");
}

TEST(JatterPromptUrlTest, RecognizesPromptUrls) {
  EXPECT_TRUE(IsPromptUrl(BuildPromptUrl(u"hello")));
  EXPECT_TRUE(IsPromptUrl(GURL(AppUrl("/prompt"))));
  EXPECT_TRUE(IsPromptUrl(GURL(AppUrl("/prompt?q=hi&ne=1,2"))));

  EXPECT_FALSE(IsPromptUrl(GURL()));
  EXPECT_FALSE(IsPromptUrl(GURL(AppUrl("/"))));
  EXPECT_FALSE(IsPromptUrl(GURL(AppUrl("/prompt/x?q=hi"))));
  EXPECT_FALSE(IsPromptUrl(GURL(AppUrl("/chats/123"))));
  EXPECT_FALSE(IsPromptUrl(
      GURL(base::StrCat({"http://", kWebAppHost, "/prompt?q=hi"}))));
  EXPECT_FALSE(IsPromptUrl(GURL("https://example.com/prompt?q=hi")));
}

}  // namespace
}  // namespace jatter
