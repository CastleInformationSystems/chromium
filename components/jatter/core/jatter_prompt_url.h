// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_JATTER_CORE_JATTER_PROMPT_URL_H_
#define COMPONENTS_JATTER_CORE_JATTER_PROMPT_URL_H_

#include <cstddef>
#include <string_view>

#include "components/jatter/core/jatter_buildflags.h"

class GURL;

namespace jatter {

// This build's Jatter web app, from //build/config/jatter_args.gni. Constants
// rather than functions so that static data, such as the @jatter starter pack
// engine, can use them.
//
// The host, e.g. "chat.jatter.ai".
inline constexpr std::string_view kWebAppHost = BUILDFLAG(JATTER_APP_HOST);
// "https://<host>/".
inline constexpr std::string_view kWebAppUrl = BUILDFLAG(JATTER_WEB_APP_URL);
// "https://<host>/prompt?q={searchTerms}": the prompt URL in TemplateURL form,
// for the @jatter keyword. TemplateURL escapes {searchTerms} the same way
// BuildPromptUrl() escapes the prompt, so both give the same URL.
//
// All three view string literals, so their data() is NUL-terminated.
inline constexpr std::string_view kPromptUrlTemplate =
    BUILDFLAG(JATTER_PROMPT_URL_TEMPLATE);

// The longest prompt the web app's /prompt route keeps, in UTF-16 code units
// (Dart's String.length). It cuts longer prompts itself; the browser cuts them
// first so that the URL stays short and no character is split in half.
inline constexpr size_t kMaxPromptLength = 512;

// `prompt` without surrounding whitespace, cut to kMaxPromptLength without
// splitting a character. This is the text that BuildPromptUrl() escapes; the
// omnibox gives it to the @jatter TemplateURL as its search terms.
std::u16string_view TrimPrompt(std::u16string_view prompt);

// The URL that opens a new Jatter chat with `prompt` as its first message:
// TrimPrompt(prompt), escaped into kPromptUrlTemplate. Returns an empty GURL
// if nothing is left after trimming.
//
// Every entry point that sends text to Jatter builds its URL here, or through
// the @jatter TemplateURL with TrimPrompt()'s text, which gives the same URL.
GURL BuildPromptUrl(std::u16string_view prompt);

// Whether `url` opens the /prompt route of this build's Jatter web app, as the
// URLs from BuildPromptUrl() do.
bool IsPromptUrl(const GURL& url);

}  // namespace jatter

#endif  // COMPONENTS_JATTER_CORE_JATTER_PROMPT_URL_H_
