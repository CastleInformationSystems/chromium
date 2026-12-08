// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/jatter/core/jatter_prompt_url.h"

#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/third_party/icu/icu_utf.h"
#include "url/gurl.h"

namespace jatter {

namespace {

constexpr std::string_view kPromptPath = "/prompt";
constexpr std::string_view kSearchTerms = "{searchTerms}";

// The three constants come from three build flags; check that they agree:
// "https://" + host + "/", and that + "prompt?q={searchTerms}".
constexpr std::string_view kHttps = "https://";
static_assert(kWebAppUrl.size() == kHttps.size() + kWebAppHost.size() + 1 &&
              kWebAppUrl.starts_with(kHttps) &&
              kWebAppUrl.substr(kHttps.size(), kWebAppHost.size()) ==
                  kWebAppHost &&
              kWebAppUrl.ends_with('/'));
static_assert(kPromptUrlTemplate.starts_with(kWebAppUrl) &&
              kPromptUrlTemplate.substr(kWebAppUrl.size()) ==
                  "prompt?q={searchTerms}");

// "https://<host>/prompt?q=", to which the escaped prompt is appended.
constexpr std::string_view kPromptUrlPrefix = kPromptUrlTemplate.substr(
    0,
    kPromptUrlTemplate.size() - kSearchTerms.size());

}  // namespace

std::u16string_view TrimPrompt(std::u16string_view prompt) {
  prompt = base::TrimWhitespace(prompt, base::TRIM_ALL);
  // Cut the text, not the escaped text: cutting after escaping can split a
  // %XX sequence.
  if (prompt.size() > kMaxPromptLength) {
    size_t length = kMaxPromptLength;
    // Don't keep the first half of a character whose second half is cut.
    if (CBU16_IS_LEAD(prompt[length - 1])) {
      --length;
    }
    prompt = prompt.substr(0, length);
  }
  return prompt;
}

GURL BuildPromptUrl(std::u16string_view prompt) {
  prompt = TrimPrompt(prompt);
  if (prompt.empty()) {
    return GURL();
  }

  // The same escaping TemplateURL applies to {searchTerms}.
  return GURL(base::StrCat(
      {kPromptUrlPrefix, base::EscapeQueryParamValue(base::UTF16ToUTF8(prompt),
                                                     /*use_plus=*/true)}));
}

bool IsPromptUrl(const GURL& url) {
  return url.is_valid() && url.SchemeIs("https") &&
         url.host() == kWebAppHost && url.path() == kPromptPath;
}

}  // namespace jatter
