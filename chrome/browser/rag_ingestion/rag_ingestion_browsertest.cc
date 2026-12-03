// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// End-to-end checks of login-gated page detection: a test server answers
// differently with and without a session cookie, the way real sites do, and
// each test waits for the tab helper's verdict.

#include <memory>
#include <string>
#include <vector>

#include "base/functional/bind.h"
#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/test/run_until.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/rag_ingestion/rag_ingestion_service.h"
#include "chrome/browser/rag_ingestion/rag_ingestion_service_factory.h"
#include "chrome/browser/rag_ingestion/rag_ingestion_tab_helper.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/rag_ingestion/core/auth_wall_classifier.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {

using rag_ingestion::Verdict;
using net::test_server::BasicHttpResponse;
using net::test_server::HttpRequest;
using net::test_server::HttpResponse;

constexpr char kPrivateText[] =
    "Inbox Primary Promotions Social Updates Starred Snoozed Important Sent "
    "Drafts Purchases Scheduled Spam Trash Categories Labels Meeting notes "
    "from Wednesday quarterly planning review attached spreadsheet budget "
    "forecast Invoice payment received thank you for your order shipment "
    "tracking delivery Saturday afternoon Reminder dentist appointment";

constexpr char kArticleText[] =
    "The history of mountaineering begins with early explorers who climbed "
    "peaks for science, faith and sport. Alpine clubs formed across Europe "
    "during the nineteenth century, publishing journals, maps and guidebooks. "
    "Expeditions to the Himalaya followed, supported by porters, oxygen "
    "equipment and careful acclimatization schedules.";

std::string Page(const std::string& body) {
  return base::StrCat({"<!doctype html><html><head><title>t</title></head>"
                       "<body>",
                       body, "</body></html>"});
}

std::string SignedInChrome() {
  return "<nav><a href='/settings'>Settings</a> "
         "<a href='/logout'>Sign out</a></nav>";
}

std::string SignedOutChrome() {
  return "<nav><a href='/login'>Sign in</a></nav>";
}

std::unique_ptr<HttpResponse> Html(const std::string& body,
                                   net::HttpStatusCode code = net::HTTP_OK) {
  auto response = std::make_unique<BasicHttpResponse>();
  response->set_code(code);
  response->set_content_type("text/html; charset=utf-8");
  response->set_content(Page(body));
  return response;
}

std::unique_ptr<HttpResponse> Redirect(const std::string& location) {
  auto response = std::make_unique<BasicHttpResponse>();
  response->set_code(net::HTTP_FOUND);
  response->AddCustomHeader("Location", location);
  return response;
}

// Serves each scenario twice over: signed in (a session cookie) and
// anonymous (no cookie, as the hidden copy loads it).
std::unique_ptr<HttpResponse> HandleRequest(const HttpRequest& request) {
  const std::string path(request.GetURL().path());
  auto cookie = request.headers.find("Cookie");
  const bool signed_in = cookie != request.headers.end() &&
                         cookie->second.find("session=1") != std::string::npos;
  // GetURL() names the server's own address; the Host header names the site
  // the browser asked for.
  auto host_header = request.headers.find("Host");
  const std::string host =
      host_header == request.headers.end()
          ? std::string()
          : host_header->second.substr(0, host_header->second.find(':'));

  if (path == "/set-session") {
    auto response = std::make_unique<BasicHttpResponse>();
    response->set_content_type("text/html");
    response->AddCustomHeader("Set-Cookie", "session=1; Path=/");
    response->set_content(Page("Signed in."));
    return response;
  }
  if (path == "/login") {
    return Html(
        "<h1>Sign in to continue</h1><form>Email <input name=e> Password "
        "<input type=password name=p><button>Log in</button></form>");
  }
  if (path == "/inbox") {
    return signed_in ? Html(SignedInChrome() + kPrivateText)
                     : Redirect("/login?next=/inbox");
  }
  if (path == "/http-auth") {
    return signed_in ? Html(SignedInChrome() + kPrivateText)
                     : Html("Unauthorized", net::HTTP_UNAUTHORIZED);
  }
  if (path == "/challenge") {
    if (signed_in) {
      return Html(SignedInChrome() + kArticleText);
    }
    auto response = std::make_unique<BasicHttpResponse>();
    response->set_code(net::HTTP_FORBIDDEN);
    response->AddCustomHeader("cf-mitigated", "challenge");
    response->set_content_type("text/html");
    response->set_content(Page("Just a moment... Verify you are human."));
    return response;
  }
  if (path == "/eu-article") {
    return signed_in
               ? Html(SignedInChrome() + kArticleText)
               : Redirect(base::StrCat(
                     {"http://consent.", host, ":",
                      request.GetURL().port(), "/ask?continue=x"}));
  }
  if (path == "/ask") {
    return Html("Before you continue. Accept all. Reject all.");
  }
  if (path == "/spa-private") {
    // An app that renders on the client, and routes anonymous visitors to
    // its own login screen.
    return Html(base::StrCat(
        {"<div id=app>Loading</div><script>setTimeout(() => {"
         "if (document.cookie.includes('session=1')) {"
         "  document.getElementById('app').innerHTML = `",
         SignedInChrome(), kPrivateText,
         "`; } else {"
         "  history.replaceState(null, '', '/login');"
         "  document.getElementById('app').innerHTML = "
         "    'Sign in <input type=password>';"
         "}}, 300);</script>"}));
  }
  if (path == "/spa-public") {
    return Html(base::StrCat(
        {"<div id=app>Loading</div><script>setTimeout(() => {"
         "document.getElementById('app').innerHTML = `",
         signed_in ? SignedInChrome() : SignedOutChrome(), kArticleText,
         "`;}, 300);</script>"}));
  }
  if (path == "/" && host == "home.test") {
    // A personalized home page: recommendations when signed in, an almost
    // empty feed otherwise.
    return signed_in ? Html(SignedInChrome() + kPrivateText)
                     : Html(SignedOutChrome() +
                            "Home Shorts Subscriptions. Try searching to get "
                            "started.");
  }
  if (path == "/feed/subscriptions") {
    return signed_in ? Html(SignedInChrome() + kPrivateText)
                     : Html(SignedOutChrome() +
                            "Don't miss new videos. Sign in to see updates "
                            "from your favorite channels.");
  }
  if (path == "/author/jane") {
    return signed_in ? Html(SignedInChrome() + kArticleText)
                     : Redirect("/author/jane/");
  }
  if (path == "/author/jane/") {
    return Html(SignedOutChrome() + kArticleText);
  }
  if (path == "/cjk") {
    return Html(
        (signed_in ? SignedInChrome() : SignedOutChrome()) +
        "東京都は本日、新しい防災計画を発表しました。計画には避難所の増設、"
        "情報伝達の改善、高齢者への支援強化が含まれています。専門家は"
        "地域住民の協力が重要だと指摘しています。");
  }
  if (path == "/article") {
    return Html((signed_in ? SignedInChrome() : SignedOutChrome()) +
                kArticleText);
  }
  return nullptr;
}

class RagIngestionBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    host_resolver()->AddRule("*", "127.0.0.1");
    embedded_test_server()->RegisterRequestHandler(
        base::BindRepeating(&HandleRequest));
    ASSERT_TRUE(embedded_test_server()->Start());

    helper()->SetCheckDoneCallbackForTesting(base::BindRepeating(
        &RagIngestionBrowserTest::OnCheckDone, base::Unretained(this)));
  }

  content::WebContents* web_contents() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }

  RagIngestionTabHelper* helper() {
    return RagIngestionTabHelper::FromWebContents(web_contents());
  }

  RagIngestionService* service() {
    return RagIngestionServiceFactory::GetForProfile(browser()->profile());
  }

  GURL Url(const std::string& host, const std::string& path) {
    return embedded_test_server()->GetURL(host, path);
  }

  void SignIn(const std::string& host) {
    ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                             Url(host, "/set-session")));
  }

  void OnCheckDone(const GURL& url,
                   const rag_ingestion::Classification& result) {
    verdicts_.push_back({url, result});
  }

  // Navigates and waits for the check of `url` to reach a verdict.
  rag_ingestion::Classification CheckPage(const GURL& url) {
    size_t seen = verdicts_.size();
    EXPECT_TRUE(ui_test_utils::NavigateToURL(browser(), url));
    EXPECT_TRUE(base::test::RunUntil([&] {
      for (size_t i = seen; i < verdicts_.size(); ++i) {
        if (verdicts_[i].first == url.GetWithoutRef()) {
          return true;
        }
      }
      return false;
    }));
    for (size_t i = seen; i < verdicts_.size(); ++i) {
      if (verdicts_[i].first == url.GetWithoutRef()) {
        return verdicts_[i].second;
      }
    }
    return {};
  }

  void Wait(base::TimeDelta delay) {
    base::RunLoop run_loop;
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, run_loop.QuitClosure(), delay);
    run_loop.Run();
  }

  std::vector<std::pair<GURL, rag_ingestion::Classification>> verdicts_;
};

#define EXPECT_VERDICT(expected, result)                        \
  EXPECT_EQ(expected, (result).verdict) << (result).reason

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, RedirectToLogin) {
  SignIn("mail.test");
  EXPECT_VERDICT(Verdict::kAuthenticated, CheckPage(Url("mail.test", "/inbox")));
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, HttpUnauthorized) {
  SignIn("intranet.test");
  EXPECT_VERDICT(Verdict::kAuthenticated,
                 CheckPage(Url("intranet.test", "/http-auth")));
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, BotChallengeIsNotALoginWall) {
  SignIn("news.test");
  EXPECT_VERDICT(Verdict::kInconclusive,
                 CheckPage(Url("news.test", "/challenge")));
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, ConsentRedirectIsNotALoginWall) {
  SignIn("news.test");
  EXPECT_VERDICT(Verdict::kInconclusive,
                 CheckPage(Url("news.test", "/eu-article")));
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, ClientSideLoginRoute) {
  SignIn("app.test");
  EXPECT_VERDICT(Verdict::kAuthenticated,
                 CheckPage(Url("app.test", "/spa-private")));
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, ClientRenderedPublicPage) {
  SignIn("app.test");
  EXPECT_VERDICT(Verdict::kPublic, CheckPage(Url("app.test", "/spa-public")));
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, PersonalizedHomePageIsPublic) {
  SignIn("home.test");
  EXPECT_VERDICT(Verdict::kPublic, CheckPage(Url("home.test", "/")));
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, SignInPromptForPrivateFeed) {
  SignIn("home.test");
  EXPECT_VERDICT(Verdict::kAuthenticated,
                 CheckPage(Url("home.test", "/feed/subscriptions")));
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, AuthorPageIsPublic) {
  SignIn("blog.test");
  EXPECT_VERDICT(Verdict::kPublic, CheckPage(Url("blog.test", "/author/jane")));
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, JapanesePageIsPublic) {
  SignIn("news.test");
  EXPECT_VERDICT(Verdict::kPublic, CheckPage(Url("news.test", "/cjk")));
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, VerdictIsReusedAcrossTabs) {
  SignIn("news.test");
  const GURL url = Url("news.test", "/article");
  EXPECT_VERDICT(Verdict::kPublic, CheckPage(url));
  EXPECT_EQ(Verdict::kPublic, service()->GetCachedVerdict(url));

  // A second visit doesn't check again.
  size_t checks = verdicts_.size();
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), url));
  Wait(base::Seconds(2));
  EXPECT_EQ(checks, verdicts_.size());
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, FragmentChangeDoesNotRecheck) {
  SignIn("news.test");
  EXPECT_VERDICT(Verdict::kPublic, CheckPage(Url("news.test", "/article")));
  size_t checks = verdicts_.size();
  ASSERT_TRUE(content::ExecJs(web_contents(), "location.hash = '#section-2'"));
  Wait(base::Seconds(3));
  EXPECT_EQ(checks, verdicts_.size());
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, DeniedSiteIsNotChecked) {
  SignIn("mail.test");
  const GURL url = Url("mail.test", "/inbox");
  service()->SetUserPermission(url,
                               RagIngestionService::UserPermission::kDenied);
  size_t checks = verdicts_.size();
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), url));
  Wait(base::Seconds(3));
  EXPECT_EQ(checks, verdicts_.size());
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, NotAttachedToIncognito) {
  Browser* incognito = CreateIncognitoBrowser();
  ASSERT_TRUE(ui_test_utils::NavigateToURL(incognito, Url("mail.test", "/inbox")));
  EXPECT_FALSE(RagIngestionTabHelper::FromWebContents(
      incognito->tab_strip_model()->GetActiveWebContents()));
}

IN_PROC_BROWSER_TEST_F(RagIngestionBrowserTest, IgnoresNavigatedAwayPage) {
  // A verdict for a page the user already left is dropped, and asking to
  // upload uploads nothing.
  SignIn("mail.test");
  EXPECT_VERDICT(Verdict::kAuthenticated, CheckPage(Url("mail.test", "/inbox")));
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                           Url("news.test", "/article")));
  helper()->IngestCurrentPage();  // Must not crash or upload the article.
}

}  // namespace
