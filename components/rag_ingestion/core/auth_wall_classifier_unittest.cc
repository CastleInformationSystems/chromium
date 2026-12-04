// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/rag_ingestion/core/auth_wall_classifier.h"

#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_util.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace rag_ingestion {
namespace {

// About 60 distinct words of a private page.
constexpr char kInboxText[] =
    "Inbox Primary Promotions Social Updates Starred Snoozed Important Sent "
    "Drafts Purchases Scheduled Spam Trash Categories Labels Meeting notes "
    "from Wednesday quarterly planning review attached spreadsheet budget "
    "forecast Invoice payment received thank you for your order shipment "
    "tracking delivery Saturday afternoon Reminder dentist appointment "
    "Thursday morning Weekly newsletter engineering hiring update interview "
    "schedule candidate feedback Project kickoff agenda milestones owners "
    "Archive Compose Settings Storage used";

constexpr char kSignInPromptText[] =
    "Sign in to continue to Mail. Email or phone. Forgot email? Create "
    "account. Help Privacy Terms";

// A long public article, shared by both copies.
constexpr char kArticleText[] =
    "The history of mountaineering begins with early explorers who climbed "
    "peaks for science, faith and sport. Alpine clubs formed across Europe "
    "during the nineteenth century, publishing journals, maps and guidebooks. "
    "Expeditions to the Himalaya followed, supported by porters, oxygen "
    "equipment and careful acclimatization schedules. Modern climbers debate "
    "fixed ropes, bottled oxygen and commercial guiding, while conservation "
    "groups campaign against litter on popular routes. Weather forecasting, "
    "satellite communication and lighter materials have changed expedition "
    "planning, yet avalanches and storms remain serious hazards.";

AuthLinkCandidate Link(std::string href, std::string text) {
  return AuthLinkCandidate{std::move(href), std::move(text)};
}

LivePage SignedInPage(const std::string& url, const std::string& text) {
  LivePage live;
  live.url = GURL(url);
  live.http_status = 200;
  live.signals.text = text;
  live.signals.auth_links = {Link("https://mail.example/logout", "Sign out")};
  return live;
}

AnonPage LoadedCopy(const std::string& url, int status,
                    const std::string& text,
                    std::vector<AuthLinkCandidate> links = {}) {
  AnonPage anon;
  anon.outcome = AnonLoadOutcome::kLoaded;
  anon.http_status = status;
  anon.url_chain = {GURL(url)};
  anon.signals.text = text;
  anon.signals.auth_links = std::move(links);
  return anon;
}

scoped_refptr<net::HttpResponseHeaders> Headers(const std::string& raw) {
  return base::MakeRefCounted<net::HttpResponseHeaders>(
      net::HttpUtil::AssembleRawHeaders(raw));
}

// --- TokenizeWords ---

TEST(AuthWallClassifierTest, TokenizesEnglishAndDropsShortWordsAndNumbers) {
  std::set<std::u16string> tokens =
      TokenizeWords("The Quick brown fox, 2024 to 42x jumps!");
  EXPECT_TRUE(tokens.contains(u"the"));
  EXPECT_TRUE(tokens.contains(u"quick"));
  EXPECT_TRUE(tokens.contains(u"jumps"));
  EXPECT_FALSE(tokens.contains(u"to"));
  EXPECT_FALSE(tokens.contains(u"2024"));
  EXPECT_FALSE(tokens.contains(u"42x"));
}

TEST(AuthWallClassifierTest, TokenizesAccentedWordsWhole) {
  std::set<std::u16string> tokens = TokenizeWords("Été à Zürich, ça déçoit");
  EXPECT_TRUE(tokens.contains(u"été"));
  EXPECT_TRUE(tokens.contains(u"zürich"));
  EXPECT_TRUE(tokens.contains(u"ça"));
  EXPECT_TRUE(tokens.contains(u"déçoit"));
}

TEST(AuthWallClassifierTest, TokenizesChineseAndJapanese) {
  EXPECT_GE(TokenizeWords("我们今天在北京开会讨论预算").size(), 3u);
  EXPECT_GE(TokenizeWords("東京都の天気予報を確認してください").size(), 3u);
  EXPECT_GE(TokenizeWords("Привет мир, это тестовая страница").size(), 4u);
}

TEST(AuthWallClassifierTest, UnspacedScriptsGivePairsOfCharacters) {
  // The same on every platform, with or without ICU's word dictionaries.
  EXPECT_EQ((std::set<std::u16string>{u"北京", u"京开", u"开会"}),
            TokenizeWords("北京开会"));
  EXPECT_EQ((std::set<std::u16string>{u"東京", u"京都"}),
            TokenizeWords("東京都"));
  // Punctuation, spaces and other scripts end a run.
  EXPECT_EQ((std::set<std::u16string>{u"東京", u"大阪", u"tokyo"}),
            TokenizeWords("東京、大阪 Tokyo"));
  // A lone character is kept.
  EXPECT_EQ((std::set<std::u16string>{u"雨"}), TokenizeWords("雨"));
  EXPECT_GE(TokenizeWords("สวัสดีครับ ยินดีต้อนรับ").size(), 8u);
}

TEST(AuthWallClassifierTest, ContainmentIsShareOfLiveWords) {
  std::set<std::u16string> live = {u"alpha", u"beta", u"gamma", u"delta"};
  std::set<std::u16string> anon = {u"alpha", u"beta", u"omega"};
  EXPECT_DOUBLE_EQ(0.5, Containment(live, anon));
  EXPECT_DOUBLE_EQ(1.0, Containment({}, anon));
}

// --- IsLoginUrl ---

TEST(AuthWallClassifierTest, LoginUrlMatchesWholeSegments) {
  EXPECT_TRUE(IsLoginUrl(GURL("https://example.com/login")));
  EXPECT_TRUE(IsLoginUrl(GURL("https://example.com/users/sign_in")));
  EXPECT_TRUE(IsLoginUrl(GURL("https://example.com/account/sign-in?next=/x")));
  EXPECT_TRUE(IsLoginUrl(GURL("https://example.com/auth/realms/x")));
  EXPECT_TRUE(IsLoginUrl(GURL("https://example.com/oauth/authorize")));
  EXPECT_TRUE(IsLoginUrl(GURL("https://www.linkedin.com/authwall?trk=x")));
  EXPECT_TRUE(IsLoginUrl(GURL("https://example.com/Account/Login.aspx")));
  EXPECT_TRUE(IsLoginUrl(GURL("https://example.de/anmelden")));

  EXPECT_FALSE(IsLoginUrl(GURL("https://example.com/author/jane")));
  EXPECT_FALSE(IsLoginUrl(GURL("https://example.com/authors/")));
  EXPECT_FALSE(IsLoginUrl(GURL("https://auth0.com/docs/quickstarts")));
  EXPECT_FALSE(IsLoginUrl(GURL("https://www.auth0.com/blog")));
  EXPECT_FALSE(IsLoginUrl(GURL("https://example.com/design/sign-language")));
  EXPECT_FALSE(IsLoginUrl(GURL("https://example.com/logout")));
  EXPECT_FALSE(IsLoginUrl(GURL("https://example.com/")));
}

TEST(AuthWallClassifierTest, LoginUrlMatchesIdentityProviders) {
  EXPECT_TRUE(IsLoginUrl(
      GURL("https://accounts.google.com/v3/signin/identifier?continue=x")));
  EXPECT_TRUE(IsLoginUrl(GURL("https://login.microsoftonline.com/common/")));
  EXPECT_TRUE(IsLoginUrl(GURL("https://acme.okta.com/app/x")));
  EXPECT_TRUE(IsLoginUrl(GURL("https://acme.us.auth0.com/u/x")));
  EXPECT_TRUE(IsLoginUrl(GURL("https://appleid.apple.com/")));
  EXPECT_TRUE(IsLoginUrl(GURL("https://idp.example.org/x?SAMLRequest=abc")));
  EXPECT_TRUE(IsLoginUrl(GURL(
      "https://example.com/x?client_id=1&redirect_uri=https://a.b/&scope=s")));
  EXPECT_FALSE(IsLoginUrl(GURL("https://www.okta.com/pricing")));
}

TEST(AuthWallClassifierTest, LogoutUrl) {
  EXPECT_TRUE(IsLogoutUrl(GURL("https://example.com/auth/logout")));
  EXPECT_TRUE(IsLogoutUrl(GURL("https://example.com/users/sign_out")));
  EXPECT_TRUE(IsLogoutUrl(GURL("https://example.com/x?action=logoff")));
  EXPECT_FALSE(IsLogoutUrl(GURL("https://example.com/login")));
}

TEST(AuthWallClassifierTest, OneTimeTokens) {
  EXPECT_TRUE(HasOneTimeTokenParams(GURL("https://a.com/cb?code=abc")));
  EXPECT_TRUE(HasOneTimeTokenParams(GURL("https://a.com/x?reset_token=1")));
  EXPECT_TRUE(HasOneTimeTokenParams(GURL("https://a.com/x?csrfToken=1")));
  EXPECT_TRUE(HasOneTimeTokenParams(GURL("https://a.com/email/unsubscribe/9")));
  EXPECT_TRUE(HasOneTimeTokenParams(GURL("https://a.com/account/confirm/9")));
  EXPECT_TRUE(HasOneTimeTokenParams(GURL("https://a.com/cb#access_token=1")));
  EXPECT_FALSE(HasOneTimeTokenParams(GURL("https://a.com/issues?q=open")));
  EXPECT_FALSE(HasOneTimeTokenParams(GURL("https://a.com/inbox#label/x")));
}

// --- DetectBotProtection ---

TEST(AuthWallClassifierTest, BotProtection) {
  EXPECT_EQ(BotProtection::kChallenge,
            DetectBotProtection(*Headers("HTTP/1.1 403 Forbidden\n"
                                         "Server: cloudflare\n"
                                         "cf-mitigated: challenge\n\n")));
  EXPECT_EQ(BotProtection::kVendorPresent,
            DetectBotProtection(*Headers("HTTP/1.1 403 Forbidden\n"
                                         "Server: cloudflare\n"
                                         "CF-RAY: 1234-AMS\n\n")));
  EXPECT_EQ(BotProtection::kVendorPresent,
            DetectBotProtection(*Headers("HTTP/1.1 403 Forbidden\n"
                                         "Server: AkamaiGHost\n\n")));
  EXPECT_EQ(BotProtection::kVendorPresent,
            DetectBotProtection(*Headers("HTTP/1.1 403 Forbidden\n"
                                         "X-DataDome: protected\n\n")));
  EXPECT_EQ(BotProtection::kChallenge,
            DetectBotProtection(*Headers("HTTP/1.1 405 Not Allowed\n"
                                         "x-amzn-waf-action: captcha\n\n")));
  EXPECT_EQ(BotProtection::kNone,
            DetectBotProtection(*Headers("HTTP/1.1 403 Forbidden\n"
                                         "Server: nginx\n\n")));
}

// --- Sign-in and sign-out links ---

TEST(AuthWallClassifierTest, SignInAndSignOutLinks) {
  PageSignals signals;
  signals.auth_links = {Link("https://example.com/users/sign_in", "Sign in")};
  EXPECT_TRUE(HasSignInLink(signals));
  EXPECT_FALSE(HasSignOutLink(signals));

  signals.auth_links = {Link("", "  Log In  ")};
  EXPECT_TRUE(HasSignInLink(signals));

  signals.auth_links = {Link("", "Sign in to continue")};
  EXPECT_TRUE(HasSignInLink(signals));

  signals.auth_links = {Link("https://example.jp/", "ログインして続行")};
  EXPECT_TRUE(HasSignInLink(signals));

  signals.auth_links = {Link("https://example.com/design", "Design ideas")};
  EXPECT_FALSE(HasSignInLink(signals));

  signals.auth_links = {Link("https://example.com/signup", "Sign up")};
  EXPECT_FALSE(HasSignInLink(signals));

  signals.auth_links = {Link("https://example.com/logout?next=/login", "")};
  EXPECT_FALSE(HasSignInLink(signals));
  EXPECT_TRUE(HasSignOutLink(signals));

  signals.auth_links = {Link("", "Déconnexion")};
  EXPECT_TRUE(HasSignOutLink(signals));
}

// --- Classify ---

TEST(AuthWallClassifierTest, LoginRedirectIsAuthenticated) {
  LivePage live = SignedInPage("https://mail.example/inbox/42", kInboxText);
  AnonPage anon = LoadedCopy("https://mail.example/inbox/42", 200,
                             kSignInPromptText);
  anon.url_chain.push_back(
      GURL("https://accounts.example.com/signin?continue=x"));
  EXPECT_EQ(Verdict::kAuthenticated, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, ClientSideLoginRouteIsAuthenticated) {
  // An SPA that renders an empty shell and then pushes /login.
  LivePage live = SignedInPage("https://app.example/doc/1", kInboxText);
  AnonPage anon = LoadedCopy("https://app.example/doc/1", 200, "");
  anon.url_chain.push_back(GURL("https://app.example/login?redirect=/doc/1"));
  EXPECT_EQ(Verdict::kAuthenticated, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, BenignRedirectIsNotLogin) {
  LivePage live = SignedInPage("https://blog.example/author/jane", kArticleText);
  AnonPage anon =
      LoadedCopy("https://blog.example/author/jane", 200, kArticleText,
                 {Link("https://blog.example/login", "Log in")});
  anon.url_chain.push_back(GURL("https://blog.example/author/jane/"));
  EXPECT_EQ(Verdict::kPublic, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, HttpAuthIsAuthenticated) {
  LivePage live = SignedInPage("https://intranet.example/wiki", kArticleText);
  AnonPage anon = LoadedCopy("https://intranet.example/wiki", 401, "");
  EXPECT_EQ(Verdict::kAuthenticated, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, BotChallengeIsInconclusive) {
  LivePage live = SignedInPage("https://news.example/story", kArticleText);
  AnonPage anon = LoadedCopy("https://news.example/story", 403,
                             "Just a moment... Verify you are human");
  anon.bot_protection = BotProtection::kChallenge;
  EXPECT_EQ(Verdict::kInconclusive, Classify(live, anon).verdict);

  anon.bot_protection = BotProtection::kVendorPresent;
  EXPECT_EQ(Verdict::kInconclusive, Classify(live, anon).verdict);

  anon.http_status = 429;
  anon.bot_protection = BotProtection::kNone;
  EXPECT_EQ(Verdict::kInconclusive, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, ForbiddenWithSignInIsAuthenticated) {
  LivePage live = SignedInPage("https://wiki.example/space/x", kArticleText);
  AnonPage anon =
      LoadedCopy("https://wiki.example/space/x", 403,
                 "You need to log in to view this page",
                 {Link("https://wiki.example/login.action", "Log in")});
  anon.bot_protection = BotProtection::kVendorPresent;
  EXPECT_EQ(Verdict::kAuthenticated, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, PrivateRepo404IsAuthenticated) {
  LivePage live = SignedInPage("https://code.example/acme/secret", kArticleText);
  AnonPage anon =
      LoadedCopy("https://code.example/acme/secret", 404,
                 "Page not found. Find code, projects, and people.",
                 {Link("https://code.example/login?return_to=x", "Sign in")});
  EXPECT_EQ(Verdict::kAuthenticated, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, AnonLoginFormIsAuthenticated) {
  LivePage live = SignedInPage("https://social.example/feed/x", kInboxText);
  AnonPage anon = LoadedCopy("https://social.example/feed/x", 200,
                             "Connect with friends. Email Password Log in");
  anon.signals.password_visible = true;
  EXPECT_EQ(Verdict::kAuthenticated, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, SoftWallOverContentIsPublic) {
  // The copy shows a sign-up form, but the article is still there under it.
  LivePage live = SignedInPage("https://qa.example/q/123", kArticleText);
  AnonPage anon = LoadedCopy(
      "https://qa.example/q/123", 200,
      std::string(kArticleText) + " Sign up to read more. Email Password",
      {Link("", "Log in")});
  anon.signals.password_visible = true;
  EXPECT_EQ(Verdict::kPublic, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, SignInPromptAtSameUrlIsAuthenticated) {
  LivePage live = SignedInPage("https://video.example/feed/subscriptions",
                               kInboxText);
  AnonPage anon = LoadedCopy(
      "https://video.example/feed/subscriptions", 200,
      "Don't miss new videos. Sign in to see updates from your favorite "
      "channels. Home Shorts Subscriptions",
      {Link("https://accounts.video.example/ServiceLogin", "Sign in")});
  EXPECT_EQ(Verdict::kAuthenticated, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, PersonalizedHomePageIsPublic) {
  // The signed-in home page shows recommendations; the anonymous one an
  // almost empty feed with a sign-in button. Home pages are never gated by
  // the content rule.
  LivePage live = SignedInPage("https://video.example/", kInboxText);
  AnonPage anon = LoadedCopy(
      "https://video.example/", 200,
      "Home Shorts Subscriptions Try searching to get started",
      {Link("https://accounts.video.example/ServiceLogin", "Sign in")});
  EXPECT_EQ(Verdict::kPublic, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, PersonalizedFullPageIsPublic) {
  // Different recommendations, but the anonymous copy is just as full.
  LivePage live = SignedInPage("https://shop.example/deals", kInboxText);
  AnonPage anon =
      LoadedCopy("https://shop.example/deals", 200, kArticleText,
                 {Link("https://shop.example/ap/signin", "Hello, sign in")});
  EXPECT_EQ(Verdict::kPublic, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, SignedOutUserSeesPublicContent) {
  // The live page itself offers a sign-in and no sign-out: the user isn't
  // signed in, so a sparser anonymous copy is churn, not a wall.
  LivePage live = SignedInPage("https://forum.example/t/1", kInboxText);
  live.signals.auth_links = {Link("https://forum.example/login", "Log in")};
  AnonPage anon =
      LoadedCopy("https://forum.example/t/1", 200, kSignInPromptText,
                 {Link("https://forum.example/login", "Log in")});
  EXPECT_EQ(Verdict::kPublic, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, ConsentRedirectIsInconclusive) {
  LivePage live = SignedInPage("https://www.video.example/watch?v=1",
                               kArticleText);
  AnonPage anon = LoadedCopy("https://www.video.example/watch?v=1", 200,
                             "Before you continue. Accept all Reject all",
                             {Link("", "Sign in")});
  anon.url_chain.push_back(GURL("https://consent.video.example/m?continue=x"));
  EXPECT_EQ(Verdict::kInconclusive, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, CrossSiteRedirectIsInconclusive) {
  LivePage live = SignedInPage("https://news.example/story/1", kArticleText);
  AnonPage anon = LoadedCopy("https://news.example/story/1", 200,
                             "Choose your country", {Link("", "Sign in")});
  anon.url_chain.push_back(GURL("https://news-international.example/"));
  EXPECT_EQ(Verdict::kInconclusive, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, EmptyAnonymousShellIsInconclusive) {
  // A client-rendered app whose anonymous copy never rendered: the old
  // "SPA safety net" called this public.
  LivePage live = SignedInPage("https://app.example/board/7", kInboxText);
  AnonPage anon = LoadedCopy("https://app.example/board/7", 200, "Loading");
  EXPECT_EQ(Verdict::kInconclusive, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, CjkPublicPageIsPublic) {
  constexpr char kNews[] =
      "東京都は本日、新しい防災計画を発表しました。計画には避難所の増設、"
      "情報伝達の改善、高齢者への支援強化が含まれています。専門家は"
      "地域住民の協力が重要だと指摘しています。";
  LivePage live = SignedInPage("https://news.example.jp/article/1", kNews);
  AnonPage anon = LoadedCopy("https://news.example.jp/article/1", 200, kNews,
                             {Link("", "ログイン")});
  EXPECT_EQ(Verdict::kPublic, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, LivePageGuards) {
  LivePage live = SignedInPage("https://site.example/login", "Email Password");
  live.signals.password_visible = true;
  AnonPage anon = LoadedCopy("https://site.example/login", 200, "x");
  EXPECT_EQ(Verdict::kNotContent, Classify(live, anon).verdict);

  live = SignedInPage("https://site.example/x", kArticleText);
  live.http_status = 500;
  EXPECT_EQ(Verdict::kNotContent, Classify(live, anon).verdict);

  live = SignedInPage("https://site.example/x", "");
  EXPECT_EQ(Verdict::kInconclusive, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, MissingCopyIsInconclusive) {
  LivePage live = SignedInPage("https://site.example/x", kInboxText);
  AnonPage anon;
  anon.outcome = AnonLoadOutcome::kSkipped;
  EXPECT_EQ(Verdict::kInconclusive, Classify(live, anon).verdict);
  anon.outcome = AnonLoadOutcome::kFailed;
  EXPECT_EQ(Verdict::kInconclusive, Classify(live, anon).verdict);

  // A copy that committed but never finished rendering still counts for
  // network evidence.
  anon.outcome = AnonLoadOutcome::kNoText;
  anon.http_status = 200;
  anon.url_chain = {GURL("https://site.example/x")};
  EXPECT_EQ(Verdict::kInconclusive, Classify(live, anon).verdict);
  anon.url_chain.push_back(GURL("https://site.example/users/sign_in"));
  EXPECT_EQ(Verdict::kAuthenticated, Classify(live, anon).verdict);
}

TEST(AuthWallClassifierTest, CacheableVerdicts) {
  EXPECT_TRUE(IsCacheableVerdict(Verdict::kAuthenticated));
  EXPECT_TRUE(IsCacheableVerdict(Verdict::kPublic));
  EXPECT_FALSE(IsCacheableVerdict(Verdict::kInconclusive));
  EXPECT_FALSE(IsCacheableVerdict(Verdict::kNotContent));
}

}  // namespace
}  // namespace rag_ingestion
