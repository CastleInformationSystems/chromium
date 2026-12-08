// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_RAG_INGESTION_CORE_AUTH_WALL_CLASSIFIER_H_
#define COMPONENTS_RAG_INGESTION_CORE_AUTH_WALL_CLASSIFIER_H_

#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "url/gurl.h"

namespace net {
class HttpResponseHeaders;
}

// Decides whether a page the user is looking at shows content that an
// anonymous visitor can't see. It compares what the user's tab shows with what
// a cookieless copy of the same URL shows, and is pure so that every platform
// gets the same answer for the same inputs.
//
// "Authenticated" means login-gated: an inbox, a bank statement, a private
// repository. A public page that is personalized for a signed-in user (a video
// site's home page, a shop's recommendations) is not authenticated.
namespace rag_ingestion {

// A link or button whose text or target suggests signing in or out. The
// extraction script only reports elements that might be one of these; the
// functions below decide.
struct AuthLinkCandidate {
  std::string href;  // Absolute URL, or empty for a button.
  std::string text;  // Visible text or accessible label, as found.
};

// What the extraction script found in one copy of the page.
struct PageSignals {
  PageSignals();
  PageSignals(const PageSignals&);
  PageSignals(PageSignals&&);
  PageSignals& operator=(const PageSignals&);
  PageSignals& operator=(PageSignals&&);
  ~PageSignals();

  std::string text;               // document.body.innerText, capped.
  bool password_visible = false;  // A rendered <input type=password>.
  std::vector<AuthLinkCandidate> auth_links;
};

// The page in the user's tab.
struct LivePage {
  LivePage();
  LivePage(const LivePage&);
  LivePage(LivePage&&);
  LivePage& operator=(const LivePage&);
  LivePage& operator=(LivePage&&);
  ~LivePage();

  GURL url;
  // HTTP status of the document's response, or 0 when unknown.
  int http_status = 0;
  PageSignals signals;
};

enum class AnonLoadOutcome {
  kSkipped,   // Not loaded on purpose (POST, one-time-token URL, ...).
  kFailed,    // Never committed, or committed an error page.
  kNoText,    // Committed, but its text couldn't be read: it timed out, or
              // the browser showed an error page.
  kLoaded,    // Committed and extracted.
};

// How bot protection showed itself in the anonymous copy's response.
enum class BotProtection {
  kNone,
  // A bot-protection vendor fronts the site; a 403 may be its block page.
  kVendorPresent,
  // The response says outright that it is a challenge or a block.
  kChallenge,
};

// The cookieless copy of the same URL.
struct AnonPage {
  AnonPage();
  AnonPage(const AnonPage&);
  AnonPage(AnonPage&&);
  AnonPage& operator=(const AnonPage&);
  AnonPage& operator=(AnonPage&&);
  ~AnonPage();

  AnonLoadOutcome outcome = AnonLoadOutcome::kFailed;
  // HTTP status of the last committed document, or 0 if none committed.
  int http_status = 0;
  // Every URL the copy went through, in order: server redirects, client
  // redirects and history.pushState/replaceState routes. The last entry is
  // where it ended up.
  std::vector<GURL> url_chain;
  bool www_authenticate = false;
  BotProtection bot_protection = BotProtection::kNone;
  // Only meaningful when `outcome` is kLoaded.
  PageSignals signals;
};

enum class Verdict {
  kAuthenticated,  // Login-gated content: offer to learn it, or learn it.
  kPublic,         // Anonymous visitors see the same content.
  kInconclusive,   // Can't tell; do nothing and don't cache.
  kNotContent,     // A login form or an error page; nothing to learn.
};

struct Classification {
  Verdict verdict = Verdict::kInconclusive;
  // Which rule decided, for debug logs.
  std::string reason;
};

Classification Classify(const LivePage& live, const AnonPage& anon);

// Whether a verdict is stable enough to reuse for the same URL.
bool IsCacheableVerdict(Verdict verdict);

const char* VerdictToString(Verdict verdict);

// --- Helpers, exposed for tests and for the loaders. ---

// Lower-cased words of `text`, split by ICU so that every script works.
// Drops numbers, and ASCII words shorter than three letters. Scripts written
// without spaces (Chinese, Japanese, Thai, ...) give overlapping pairs of
// characters, so that every platform gets the same tokens whatever word
// dictionaries its ICU data has.
std::set<std::u16string> TokenizeWords(std::string_view utf8_text);

// The share of `live`'s words that also appear in `anon`. 1 when `live` is
// empty.
double Containment(const std::set<std::u16string>& live,
                   const std::set<std::u16string>& anon);

// Whether `url` is a sign-in page or an identity provider: a path segment
// such as /login, /users/sign_in or /oauth/authorize, a host such as
// accounts.google.com or login.microsoftonline.com, or a SAML or OAuth request.
// Matches whole segments, so /author/jane is not one.
bool IsLoginUrl(const GURL& url);

// Whether `url` signs the user out.
bool IsLogoutUrl(const GURL& url);

// Whether reloading `url` could consume or repeat something: one-time tokens,
// email confirmation, unsubscribe or password-reset links.
bool HasOneTimeTokenParams(const GURL& url);

BotProtection DetectBotProtection(const net::HttpResponseHeaders& headers);

bool HasSignInLink(const PageSignals& signals);
bool HasSignOutLink(const PageSignals& signals);

}  // namespace rag_ingestion

#endif  // COMPONENTS_RAG_INGESTION_CORE_AUTH_WALL_CLASSIFIER_H_
