// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/rag_ingestion/core/auth_wall_classifier.h"

#include <algorithm>
#include <string_view>
#include <vector>

#include "base/containers/fixed_flat_set.h"
#include "base/i18n/break_iterator.h"
#include "base/i18n/case_conversion.h"
#include "base/i18n/char_iterator.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/base/url_util.h"
#include "net/http/http_response_headers.h"

namespace rag_ingestion {

namespace {

// Scripts written without spaces between words. ICU splits them into words
// with dictionaries that not every platform ships (iOS's ICU data has none),
// so they are compared as overlapping pairs of characters instead: the same
// tokens on every platform.
bool IsUnspacedScript(int32_t c) {
  return (c >= 0x0E00 && c <= 0x0EFF) ||  // Thai, Lao.
         (c >= 0x1000 && c <= 0x109F) ||  // Myanmar.
         (c >= 0x1780 && c <= 0x17FF) ||  // Khmer.
         c == 0x3005 || c == 0x3006 ||     // Ideographic iteration marks.
         (c >= 0x3040 && c <= 0x30FF) ||  // Hiragana, Katakana.
         (c >= 0x31F0 && c <= 0x31FF) ||  // Katakana extensions.
         (c >= 0x3400 && c <= 0x4DBF) ||  // CJK extension A.
         (c >= 0x4E00 && c <= 0x9FFF) ||  // CJK ideographs.
         (c >= 0xF900 && c <= 0xFAFF) ||  // CJK compatibility ideographs.
         (c >= 0xFF66 && c <= 0xFF9F) ||  // Halfwidth Katakana.
         (c >= 0x20000 && c <= 0x3FFFF);  // CJK extensions B and later.
}

bool StartsWithUnspacedScript(std::u16string_view text) {
  return !text.empty() &&
         IsUnspacedScript(base::i18n::UTF16CharIterator(text).get());
}

// Adds the overlapping pairs of characters of `run`, or `run` itself if it is
// a single character.
void AddCharacterPairs(std::u16string_view run,
                       std::set<std::u16string>& tokens) {
  std::vector<std::u16string_view> chars;
  base::i18n::UTF16CharIterator it(run);
  while (!it.end()) {
    const size_t start = it.array_pos();
    it.Advance();
    chars.push_back(run.substr(start, it.array_pos() - start));
  }
  if (chars.size() == 1) {
    tokens.emplace(chars[0]);
    return;
  }
  for (size_t i = 0; i + 1 < chars.size(); ++i) {
    tokens.insert(base::StrCat({chars[i], chars[i + 1]}));
  }
}

// The anonymous copy needs at least this many words to count as rendered.
constexpr size_t kMinAnonTokens = 5;
// The content comparison needs at least this many words on the live page.
constexpr size_t kMinLiveTokensToCompare = 20;
// Login-gated content: the anonymous copy shows less than this share of the
// live page's words...
constexpr double kMaxGatedContainment = 0.35;
// ...and has fewer than this many words for each word of the live page.
constexpr double kMaxGatedAnonToLiveRatio = 0.4;
// An anonymous login form only counts if the copy also lacks most of the
// content; soft walls that cover the content with a form don't.
constexpr double kMaxContainmentBehindLoginForm = 0.5;

// Path segments that are a sign-in page wherever they appear in the segment
// ("ServiceLogin", "login.php", "userlogin").
constexpr std::string_view kLoginSegmentParts[] = {"login", "signin", "logon"};

// Path segments that are a sign-in page only as the whole segment, so that
// "/author" and "/authors" aren't.
constexpr auto kLoginSegments = base::MakeFixedFlatSet<std::string_view>({
    "accedi",        "adfs",       "anmelden",     "auth",
    "authenticate",  "authorize",  "authwall",     "connexion",
    "einloggen",     "entrar",     "giris",        "idp",
    "iniciar-sesion", "iniciarsesion", "inloggen", "log-in",
    "log_in",        "logowanie",  "oauth",        "oauth2",
    "saml",          "saml2",      "sign-in",      "sign_in",
    "sso",
});

// First host labels of sign-in hosts: accounts.google.com,
// login.microsoftonline.com, auth.openai.com, id.atlassian.com.
constexpr auto kLoginHostLabels = base::MakeFixedFlatSet<std::string_view>({
    "accounts", "auth", "id", "idp", "login", "signin", "sso",
});

constexpr std::string_view kLoginHosts[] = {
    "appleid.apple.com",
    "idmsa.apple.com",
};

// Identity providers whose tenants are subdomains: acme.okta.com.
constexpr std::string_view kLoginHostSuffixes[] = {
    ".auth0.com",    ".b2clogin.com",       ".duosecurity.com",
    ".okta.com",     ".oktapreview.com",    ".onelogin.com",
    ".pingone.com",  ".amazoncognito.com",
};

constexpr std::string_view kLogoutUrlParts[] = {
    "logout",  "log-out",  "log_out",  "logoff", "log-off",
    "signout", "sign-out", "sign_out", "signoff", "abmelden",
    "deconnexion", "uitloggen", "wyloguj",
};

constexpr std::string_view kConsentHostLabels[] = {"consent", "guce"};
constexpr std::string_view kConsentPathParts[] = {
    "consent", "gdpr", "cookiewall", "cookie-wall", "privacy-gate"};

// Query parameters that carry something a second request could use up.
constexpr auto kOneTimeParams = base::MakeFixedFlatSet<std::string_view>({
    "access_token", "auth", "code", "id_token", "magic", "nonce",
    "otp", "sig", "signature", "ticket", "token",
    "x-amz-signature",
});

// Path segments of links that act when they are opened.
constexpr std::string_view kOneTimePathParts[] = {
    "activate", "confirm", "magic-link", "magiclink", "one-time",
    "reset", "unsubscribe", "verify", "verification",
};

// Link texts, lower-cased, that ask the visitor to sign in.
constexpr std::string_view kSignInTexts[] = {
    "sign in", "sign-in", "signin", "log in", "log-in", "login", "sign on",
    "log on", "logon",
    "anmelden", "einloggen",                     // de
    "se connecter", "connexion",                 // fr
    "iniciar sesión", "inicia sesión", "acceder",  // es
    "entrar", "fazer login",                     // pt
    "accedi", "accesso",                         // it
    "inloggen",                                  // nl
    "zaloguj się", "zaloguj",                    // pl
    "logga in", "log ind", "logg inn",           // sv, da, nb
    "kirjaudu sisään",                           // fi
    "přihlásit se",                              // cs
    "bejelentkezés",                             // hu
    "giriş yap", "oturum aç",                    // tr
    "войти", "вход",                             // ru
    "σύνδεση",                                   // el
    "התחברות",                                   // he
    "تسجيل الدخول",                              // ar
    "đăng nhập",                                 // vi
    "masuk",                                     // id
    "เข้าสู่ระบบ",                                 // th
    "लॉग इन करें",                                // hi
    "ログイン", "サインイン",                    // ja
    "登录", "登入",                              // zh
    "로그인",                                    // ko
};

// Link texts, lower-cased, that sign the user out.
constexpr std::string_view kSignOutTexts[] = {
    "sign out", "sign-out", "signout", "log out", "log-out", "logout",
    "log off", "sign off",
    "abmelden", "ausloggen",                     // de
    "se déconnecter", "déconnexion",             // fr
    "cerrar sesión",                             // es
    "sair",                                      // pt
    "esci",                                      // it
    "uitloggen", "afmelden",                     // nl
    "wyloguj się", "wyloguj",                    // pl
    "logga ut", "log ud", "logg ut",             // sv, da, nb
    "kirjaudu ulos",                             // fi
    "odhlásit se",                               // cs
    "kijelentkezés",                             // hu
    "çıkış yap", "oturumu kapat",                // tr
    "выйти", "выход",                            // ru
    "αποσύνδεση",                                // el
    "התנתקות",                                   // he
    "تسجيل الخروج",                              // ar
    "đăng xuất",                                 // vi
    "keluar",                                    // id
    "ออกจากระบบ",                                  // th
    "लॉग आउट",                                   // hi
    "ログアウト", "サインアウト",                // ja
    "退出", "退出登录", "登出",                  // zh
    "로그아웃",                                  // ko
};

// Link texts longer than this are content, not a sign-in or sign-out control.
constexpr size_t kMaxAuthLinkTextLength = 40;

std::string_view StripWww(std::string_view host) {
  if (base::StartsWith(host, "www.")) {
    host.remove_prefix(4);
  }
  return host;
}

std::string_view FirstLabel(std::string_view host) {
  size_t dot = host.find('.');
  return dot == std::string_view::npos ? std::string_view() : host.substr(0, dot);
}

// Lower-cased, non-empty path segments of `url`, with any file extension
// ("login.php") kept.
std::vector<std::string> PathSegments(const GURL& url) {
  return base::SplitString(base::ToLowerASCII(url.path()), "/",
                           base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
}

bool IsRootPath(const GURL& url) {
  return url.path().empty() || url.path() == "/";
}

bool ContainsAny(std::string_view haystack,
                 base::span<const std::string_view> needles) {
  return std::ranges::any_of(needles, [haystack](std::string_view needle) {
    return haystack.find(needle) != std::string_view::npos;
  });
}

bool SegmentIsLogin(std::string_view segment) {
  if (ContainsAny(segment, kLoginSegmentParts)) {
    return true;
  }
  // "sign_in.aspx" and "sso.html" are the segment with an extension.
  std::string_view stem = segment.substr(0, segment.find('.'));
  return kLoginSegments.contains(stem);
}

bool IsLoginHost(std::string_view host) {
  host = StripWww(host);
  if (kLoginHostLabels.contains(FirstLabel(host))) {
    return true;
  }
  if (std::ranges::contains(kLoginHosts, host)) {
    return true;
  }
  return std::ranges::any_of(kLoginHostSuffixes, [host](std::string_view s) {
    return base::EndsWith(host, s);
  });
}

bool IsConsentUrl(const GURL& url) {
  std::string_view first_label = FirstLabel(StripWww(url.host()));
  if (std::ranges::contains(kConsentHostLabels, first_label)) {
    return true;
  }
  for (const std::string& segment : PathSegments(url)) {
    if (ContainsAny(segment, kConsentPathParts)) {
      return true;
    }
  }
  return false;
}

// `text` lower-cased with ICU, whitespace collapsed and trimmed.
std::string NormalizeLinkText(std::string_view text) {
  std::u16string folded = base::i18n::FoldCase(base::UTF8ToUTF16(text));
  return base::UTF16ToUTF8(base::CollapseWhitespace(folded, true));
}

// Whether `text` is `phrase`, or starts with it followed by a word break
// ("sign in to continue", "log in / register").
bool TextStartsWithPhrase(std::string_view text, std::string_view phrase) {
  if (!base::StartsWith(text, phrase)) {
    return false;
  }
  if (text.size() == phrase.size()) {
    return true;
  }
  // Scripts without spaces ("ログインして続行") continue straight on.
  return !base::IsAsciiAlphaNumeric(text[phrase.size()]);
}

bool TextMatchesAny(std::string_view normalized_text,
                    base::span<const std::string_view> phrases) {
  if (normalized_text.empty() ||
      normalized_text.size() > kMaxAuthLinkTextLength * 4) {
    return false;
  }
  return std::ranges::any_of(phrases, [normalized_text](std::string_view p) {
    return TextStartsWithPhrase(normalized_text, p);
  });
}

bool IsSignOutCandidate(const AuthLinkCandidate& link,
                        std::string_view normalized_text) {
  GURL href(link.href);
  if (href.is_valid() && href.SchemeIsHTTPOrHTTPS() && IsLogoutUrl(href)) {
    return true;
  }
  return TextMatchesAny(normalized_text, kSignOutTexts);
}

bool IsSignInCandidate(const AuthLinkCandidate& link,
                       std::string_view normalized_text) {
  GURL href(link.href);
  if (href.is_valid() && href.SchemeIsHTTPOrHTTPS() && IsLoginUrl(href)) {
    return true;
  }
  return TextMatchesAny(normalized_text, kSignInTexts);
}

bool NeedsHttpAuth(int status) {
  return status == 401 || status == 407;
}

bool IsSuccess(int status) {
  return status >= 200 && status < 300;
}

}  // namespace

PageSignals::PageSignals() = default;
PageSignals::PageSignals(const PageSignals&) = default;
PageSignals::PageSignals(PageSignals&&) = default;
PageSignals& PageSignals::operator=(const PageSignals&) = default;
PageSignals& PageSignals::operator=(PageSignals&&) = default;
PageSignals::~PageSignals() = default;

LivePage::LivePage() = default;
LivePage::LivePage(const LivePage&) = default;
LivePage::LivePage(LivePage&&) = default;
LivePage& LivePage::operator=(const LivePage&) = default;
LivePage& LivePage::operator=(LivePage&&) = default;
LivePage::~LivePage() = default;

AnonPage::AnonPage() = default;
AnonPage::AnonPage(const AnonPage&) = default;
AnonPage::AnonPage(AnonPage&&) = default;
AnonPage& AnonPage::operator=(const AnonPage&) = default;
AnonPage& AnonPage::operator=(AnonPage&&) = default;
AnonPage::~AnonPage() = default;

std::set<std::u16string> TokenizeWords(std::string_view utf8_text) {
  std::set<std::u16string> tokens;
  std::u16string text = base::UTF8ToUTF16(utf8_text);
  base::i18n::BreakIterator iter(text, base::i18n::BreakIterator::BREAK_WORD);
  if (!iter.Init()) {
    return tokens;
  }
  // Consecutive segments in unspaced scripts, however ICU split them.
  std::u16string run;
  while (iter.Advance()) {
    std::u16string_view word = iter.GetString();
    if (StartsWithUnspacedScript(word)) {
      run.append(word);
      continue;
    }
    if (!run.empty()) {
      AddCharacterPairs(run, tokens);
      run.clear();
    }
    if (!iter.IsWord()) {
      continue;
    }
    // Numbers are counts, prices and dates: they churn between loads.
    if (std::ranges::any_of(word, [](char16_t c) {
          return base::IsAsciiDigit(c);
        })) {
      continue;
    }
    // Short ASCII words are mostly stop words.
    const size_t min_length = base::IsStringASCII(word) ? 3 : 2;
    if (word.size() < min_length) {
      continue;
    }
    tokens.insert(base::i18n::FoldCase(word));
  }
  if (!run.empty()) {
    AddCharacterPairs(run, tokens);
  }
  return tokens;
}

double Containment(const std::set<std::u16string>& live,
                   const std::set<std::u16string>& anon) {
  if (live.empty()) {
    return 1.0;
  }
  size_t shared = std::ranges::count_if(
      live, [&anon](const std::u16string& token) {
        return anon.contains(token);
      });
  return static_cast<double>(shared) / static_cast<double>(live.size());
}

bool IsLoginUrl(const GURL& url) {
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  if (IsLogoutUrl(url)) {
    return false;
  }
  if (IsLoginHost(url.host())) {
    return true;
  }
  for (const std::string& segment : PathSegments(url)) {
    if (SegmentIsLogin(segment)) {
      return true;
    }
  }
  // SAML and OAuth requests, wherever they are served from.
  bool has_client_id = false;
  bool has_oauth_target = false;
  for (net::QueryIterator it(url); !it.IsAtEnd(); it.Advance()) {
    std::string key = base::ToLowerASCII(it.GetKey());
    if (key == "samlrequest") {
      return true;
    }
    has_client_id |= key == "client_id";
    has_oauth_target |= key == "redirect_uri" || key == "response_type";
  }
  return has_client_id && has_oauth_target;
}

bool IsLogoutUrl(const GURL& url) {
  if (!url.is_valid()) {
    return false;
  }
  std::string path_and_query =
      base::ToLowerASCII(base::StrCat({url.path(), "?", url.query()}));
  return ContainsAny(path_and_query, kLogoutUrlParts);
}

bool HasOneTimeTokenParams(const GURL& url) {
  if (!url.is_valid()) {
    return false;
  }
  for (net::QueryIterator it(url); !it.IsAtEnd(); it.Advance()) {
    std::string key = base::ToLowerASCII(it.GetKey());
    if (kOneTimeParams.contains(key) || base::EndsWith(key, "_token") ||
        base::EndsWith(key, "token")) {
      return true;
    }
  }
  for (const std::string& segment : PathSegments(url)) {
    if (ContainsAny(segment, kOneTimePathParts)) {
      return true;
    }
  }
  // OAuth implicit-flow tokens arrive in the fragment.
  std::string ref = base::ToLowerASCII(url.ref());
  return ref.find("access_token=") != std::string::npos ||
         ref.find("id_token=") != std::string::npos;
}

BotProtection DetectBotProtection(const net::HttpResponseHeaders& headers) {
  // Cloudflare marks its challenges, AWS WAF its CAPTCHAs and challenges,
  // and DataDome its blocks.
  if (headers.HasHeader("cf-mitigated") ||
      headers.HasHeader("x-amzn-waf-action") || headers.HasHeader("x-dd-b")) {
    return BotProtection::kChallenge;
  }
  std::string server =
      base::ToLowerASCII(headers.GetNormalizedHeader("server").value_or(""));
  if (server.find("cloudflare") != std::string::npos ||
      server.find("akamaighost") != std::string::npos ||
      server.find("ddos-guard") != std::string::npos ||
      server.find("sucuri") != std::string::npos) {
    return BotProtection::kVendorPresent;
  }
  constexpr std::string_view kVendorHeaders[] = {
      "cf-ray", "x-datadome", "x-iinfo", "x-sucuri-id", "akamai-grn",
  };
  for (std::string_view header : kVendorHeaders) {
    if (headers.HasHeader(header)) {
      return BotProtection::kVendorPresent;
    }
  }
  std::string cdn =
      base::ToLowerASCII(headers.GetNormalizedHeader("x-cdn").value_or(""));
  if (cdn.find("imperva") != std::string::npos ||
      cdn.find("incapsula") != std::string::npos) {
    return BotProtection::kVendorPresent;
  }
  return BotProtection::kNone;
}

bool HasSignInLink(const PageSignals& signals) {
  for (const AuthLinkCandidate& link : signals.auth_links) {
    std::string text = NormalizeLinkText(link.text);
    if (IsSignOutCandidate(link, text)) {
      continue;
    }
    if (IsSignInCandidate(link, text)) {
      return true;
    }
  }
  return false;
}

bool HasSignOutLink(const PageSignals& signals) {
  for (const AuthLinkCandidate& link : signals.auth_links) {
    if (IsSignOutCandidate(link, NormalizeLinkText(link.text))) {
      return true;
    }
  }
  return false;
}

bool IsCacheableVerdict(Verdict verdict) {
  return verdict == Verdict::kAuthenticated || verdict == Verdict::kPublic;
}

const char* VerdictToString(Verdict verdict) {
  switch (verdict) {
    case Verdict::kAuthenticated:
      return "authenticated";
    case Verdict::kPublic:
      return "public";
    case Verdict::kInconclusive:
      return "inconclusive";
    case Verdict::kNotContent:
      return "not-content";
  }
  return "unknown";
}

Classification Classify(const LivePage& live, const AnonPage& anon) {
  // 1. The user's own page: a login form or an error has nothing to learn.
  if (live.signals.password_visible) {
    return {Verdict::kNotContent, "live page shows a password field"};
  }
  if (live.http_status >= 400) {
    return {Verdict::kNotContent,
            base::StrCat({"live page is HTTP ",
                          base::NumberToString(live.http_status)})};
  }
  const std::set<std::u16string> live_tokens =
      TokenizeWords(live.signals.text);
  if (live_tokens.empty()) {
    return {Verdict::kInconclusive, "live page has no text"};
  }

  // 2. Without an anonymous copy there is nothing to compare with.
  if (anon.outcome == AnonLoadOutcome::kSkipped) {
    return {Verdict::kInconclusive, "anonymous copy skipped"};
  }
  if (anon.outcome == AnonLoadOutcome::kFailed || anon.http_status == 0) {
    return {Verdict::kInconclusive, "anonymous copy failed"};
  }

  // A user who sees a sign-in link and no sign-out link isn't signed in, so
  // what they see is public. Only network evidence overrides this.
  const bool live_sign_out = HasSignOutLink(live.signals);
  const bool live_looks_signed_in =
      live_sign_out || !HasSignInLink(live.signals);
  const bool anon_loaded = anon.outcome == AnonLoadOutcome::kLoaded;
  const bool anon_asks_to_sign_in =
      anon_loaded &&
      (anon.signals.password_visible || HasSignInLink(anon.signals));

  // 3. HTTP authentication.
  if (NeedsHttpAuth(anon.http_status) || anon.www_authenticate) {
    return {Verdict::kAuthenticated, "anonymous copy needs HTTP auth"};
  }

  // 4. Sent to a sign-in page. Whole path segments and known identity
  // providers only, so /author/... and redirects that add a slash or www.
  // don't count.
  if (!IsLoginUrl(live.url)) {
    for (const GURL& hop : anon.url_chain) {
      if (IsLoginUrl(hop)) {
        return {Verdict::kAuthenticated,
                base::StrCat({"anonymous copy sent to sign-in page ",
                              hop.possibly_invalid_spec()})};
      }
    }
  }

  // 5. Bot protection and server trouble say nothing about login.
  if (anon.bot_protection == BotProtection::kChallenge) {
    return {Verdict::kInconclusive, "anonymous copy was challenged"};
  }
  if (anon.http_status == 429 || anon.http_status >= 500) {
    return {Verdict::kInconclusive,
            base::StrCat({"anonymous copy is HTTP ",
                          base::NumberToString(anon.http_status)})};
  }

  // 6. Forbidden or hidden from anonymous visitors. A 403 from a site behind
  // a bot-protection vendor may be its block page, so it needs the copy to ask
  // for a sign-in. Sites such as GitHub answer private pages with 404.
  if (anon.http_status == 403) {
    const bool evidence =
        anon_asks_to_sign_in ||
        (anon.bot_protection == BotProtection::kNone && live_sign_out);
    if (evidence && live_looks_signed_in) {
      return {Verdict::kAuthenticated, "anonymous copy is HTTP 403"};
    }
    return {Verdict::kInconclusive, "anonymous copy is HTTP 403 (no sign-in)"};
  }
  if (anon.http_status == 404 || anon.http_status == 410) {
    const bool live_ok = live.http_status == 0 || IsSuccess(live.http_status);
    if (live_ok && live_looks_signed_in &&
        (anon_asks_to_sign_in || live_sign_out)) {
      return {Verdict::kAuthenticated,
              "anonymous copy is HTTP 404 for a signed-in page"};
    }
    return {Verdict::kInconclusive, "anonymous copy is HTTP 404"};
  }
  if (anon.http_status >= 400) {
    return {Verdict::kInconclusive,
            base::StrCat({"anonymous copy is HTTP ",
                          base::NumberToString(anon.http_status)})};
  }

  // 7. A copy that ended up somewhere else can't be compared: a consent page,
  // a country site, another domain.
  if (!anon.url_chain.empty()) {
    const GURL& final_url = anon.url_chain.back();
    if (IsConsentUrl(final_url) && !IsConsentUrl(live.url)) {
      return {Verdict::kInconclusive, "anonymous copy sent to a consent page"};
    }
    if (final_url.is_valid() &&
        !net::registry_controlled_domains::SameDomainOrHost(
            final_url, live.url,
            net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES)) {
      return {Verdict::kInconclusive, "anonymous copy left the site"};
    }
  }

  if (!anon_loaded) {
    return {Verdict::kInconclusive, "anonymous copy has no readable text"};
  }

  const std::set<std::u16string> anon_tokens =
      TokenizeWords(anon.signals.text);
  const double containment = Containment(live_tokens, anon_tokens);

  // 8. A login form instead of the content.
  if (anon.signals.password_visible && live_looks_signed_in &&
      containment < kMaxContainmentBehindLoginForm) {
    return {Verdict::kAuthenticated, "anonymous copy shows a login form"};
  }

  // 9. Content comparison needs both copies to have rendered.
  if (anon_tokens.size() < kMinAnonTokens) {
    return {Verdict::kInconclusive, "anonymous copy has no text"};
  }
  if (live_tokens.size() < kMinLiveTokensToCompare) {
    return {Verdict::kInconclusive, "live page has too little text"};
  }

  // 10. Login-gated content: the anonymous copy is a short sign-in prompt
  // that shares little with the page. Site home pages are left out: they are
  // where sites personalize most, and where anonymous visitors get a
  // marketing page or an empty feed.
  const double ratio = static_cast<double>(anon_tokens.size()) /
                       static_cast<double>(live_tokens.size());
  const std::string numbers = base::StrCat(
      {" (containment ", base::NumberToString(containment), ", anon/live ",
       base::NumberToString(ratio), ")"});
  if (IsRootPath(live.url)) {
    return {Verdict::kPublic, base::StrCat({"site home page", numbers})};
  }
  if (containment < kMaxGatedContainment &&
      ratio < kMaxGatedAnonToLiveRatio && HasSignInLink(anon.signals) &&
      live_looks_signed_in) {
    return {Verdict::kAuthenticated,
            base::StrCat({"anonymous copy is a sign-in prompt", numbers})};
  }
  return {Verdict::kPublic,
          base::StrCat({"anonymous copy shows the content", numbers})};
}

}  // namespace rag_ingestion
