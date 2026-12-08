// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/jatter/rag_ingestion_anon_loader.h"

#import <WebKit/WebKit.h>

#import <memory>
#import <string>

#import "base/functional/bind.h"
#import "base/functional/callback_helpers.h"
#import "base/run_loop.h"
#import "base/strings/strcat.h"
#import "base/strings/sys_string_conversions.h"
#import "base/test/task_environment.h"
#import "base/test/test_future.h"
#import "net/http/http_status_code.h"
#import "net/test/embedded_test_server/embedded_test_server.h"
#import "net/test/embedded_test_server/http_request.h"
#import "net/test/embedded_test_server/http_response.h"
#import "testing/gtest/include/gtest/gtest.h"
#import "url/gurl.h"

namespace {

using net::test_server::BasicHttpResponse;
using net::test_server::HttpRequest;
using net::test_server::HttpResponse;
using rag_ingestion::AnonLoadOutcome;
using rag_ingestion::AnonPage;
using rag_ingestion::BotProtection;

constexpr char kArticleText[] =
    "The history of mountaineering begins with early explorers who climbed "
    "peaks for science, faith and sport.";

std::string Page(const std::string& body) {
  return base::StrCat({"<!doctype html><html><head><title>t</title></head>"
                       "<body>",
                       body, "</body></html>"});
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

std::string Header(const HttpRequest& request, const std::string& name) {
  auto it = request.headers.find(name);
  return it == request.headers.end() ? "none" : it->second;
}

// What an anonymous visitor gets: the hidden copy never has cookies.
std::unique_ptr<HttpResponse> HandleRequest(const HttpRequest& request) {
  const std::string path(request.GetURL().path());
  if (path == "/article") {
    return Html(kArticleText);
  }
  if (path == "/echo") {
    return Html(base::StrCat({"cookie=", Header(request, "Cookie"),
                              " agent=", Header(request, "User-Agent")}));
  }
  if (path == "/set-session") {
    auto response = std::make_unique<BasicHttpResponse>();
    response->set_code(net::HTTP_FOUND);
    response->AddCustomHeader("Set-Cookie", "session=1; Path=/");
    response->AddCustomHeader("Location", "/echo");
    return response;
  }
  if (path == "/inbox") {
    return Redirect("/login?next=/inbox");
  }
  if (path == "/login") {
    return Html(
        "<h1>Sign in to continue</h1><form>Email <input name=e> Password "
        "<input type=password name=p><button>Log in</button></form>");
  }
  if (path == "/unauthorized") {
    return Html("Unauthorized", net::HTTP_UNAUTHORIZED);
  }
  if (path == "/basic-auth") {
    auto response = std::make_unique<BasicHttpResponse>();
    response->set_code(net::HTTP_UNAUTHORIZED);
    response->AddCustomHeader("WWW-Authenticate", "Basic realm=\"intranet\"");
    response->set_content_type("text/html");
    response->set_content(Page("Authorization required."));
    return response;
  }
  if (path == "/challenge") {
    auto response = std::make_unique<BasicHttpResponse>();
    response->set_code(net::HTTP_FORBIDDEN);
    response->AddCustomHeader("cf-mitigated", "challenge");
    response->set_content_type("text/html");
    response->set_content(Page("Just a moment... Verify you are human."));
    return response;
  }
  if (path == "/spa-private") {
    // An app that renders on the client and routes anonymous visitors to its
    // own login screen.
    return Html(
        "<div id=app>Loading</div><script>setTimeout(() => {"
        "history.replaceState(null, '', '/login');"
        "document.getElementById('app').innerHTML = "
        "  'Sign in <input type=password>';"
        "}, 300);</script>");
  }
  if (path == "/download") {
    auto response = std::make_unique<BasicHttpResponse>();
    response->set_content_type("application/octet-stream");
    response->AddCustomHeader("Content-Disposition",
                              "attachment; filename=report.bin");
    response->set_content("0123456789");
    return response;
  }
  if (path == "/hang") {
    return std::make_unique<net::test_server::HungResponse>();
  }
  return nullptr;
}

class AnonPageLoaderTest : public testing::Test {
 protected:
  void SetUp() override {
    server_.RegisterRequestHandler(base::BindRepeating(&HandleRequest));
    ASSERT_TRUE(server_.Start());
  }

  AnonPage Load(const std::string& path,
                const std::string& user_agent = std::string()) {
    AnonPageLoader::Params params;
    params.url = server_.GetURL(path);
    params.user_agent = user_agent;
    base::test::TestFuture<AnonPage> future;
    AnonPageLoader loader(params, future.GetCallback());
    loader.Start();
    return future.Take();
  }

  GURL Url(const std::string& path) { return server_.GetURL(path); }

  base::test::TaskEnvironment task_environment_{
      base::test::TaskEnvironment::MainThreadType::UI};
  net::EmbeddedTestServer server_;
};

TEST_F(AnonPageLoaderTest, ReadsPage) {
  AnonPage page = Load("/article");
  EXPECT_EQ(AnonLoadOutcome::kLoaded, page.outcome);
  EXPECT_EQ(200, page.http_status);
  EXPECT_EQ(std::vector<GURL>{Url("/article")}, page.url_chain);
  EXPECT_EQ(BotProtection::kNone, page.bot_protection);
  EXPECT_FALSE(page.www_authenticate);
  EXPECT_NE(std::string::npos, page.signals.text.find("mountaineering"));
  EXPECT_FALSE(page.signals.password_visible);
}

TEST_F(AnonPageLoaderTest, SendsUserAgent) {
  AnonPage page = Load("/echo", "JatterTest/1.0 Mobile");
  ASSERT_EQ(AnonLoadOutcome::kLoaded, page.outcome);
  EXPECT_NE(std::string::npos,
            page.signals.text.find("agent=JatterTest/1.0 Mobile"))
      << page.signals.text;
}

TEST_F(AnonPageLoaderTest, RecordsServerRedirectToLogin) {
  AnonPage page = Load("/inbox");
  EXPECT_EQ(AnonLoadOutcome::kLoaded, page.outcome);
  EXPECT_EQ(200, page.http_status);
  EXPECT_EQ((std::vector<GURL>{Url("/inbox"), Url("/login?next=/inbox")}),
            page.url_chain);
  EXPECT_TRUE(page.signals.password_visible);
}

TEST_F(AnonPageLoaderTest, RecordsClientSideRouteToLogin) {
  AnonPage page = Load("/spa-private");
  EXPECT_EQ(AnonLoadOutcome::kLoaded, page.outcome);
  EXPECT_EQ((std::vector<GURL>{Url("/spa-private"), Url("/login")}),
            page.url_chain);
  EXPECT_TRUE(page.signals.password_visible);
}

TEST_F(AnonPageLoaderTest, ReadsErrorStatus) {
  AnonPage page = Load("/unauthorized");
  EXPECT_EQ(AnonLoadOutcome::kLoaded, page.outcome);
  EXPECT_EQ(401, page.http_status);
  EXPECT_FALSE(page.www_authenticate);
}

TEST_F(AnonPageLoaderTest, HttpAuthChallengeEndsTheLoad) {
  AnonPage page = Load("/basic-auth");
  EXPECT_EQ(AnonLoadOutcome::kNoText, page.outcome);
  EXPECT_EQ(401, page.http_status);
  EXPECT_TRUE(page.www_authenticate);
}

TEST_F(AnonPageLoaderTest, DetectsBotChallenge) {
  AnonPage page = Load("/challenge");
  EXPECT_EQ(403, page.http_status);
  EXPECT_EQ(BotProtection::kChallenge, page.bot_protection);
}

TEST_F(AnonPageLoaderTest, DownloadIsNotRead) {
  AnonPage page = Load("/download");
  EXPECT_EQ(AnonLoadOutcome::kFailed, page.outcome);
  EXPECT_TRUE(page.signals.text.empty());
}

TEST_F(AnonPageLoaderTest, TimesOut) {
  const base::TimeTicks start = base::TimeTicks::Now();
  AnonPage page = Load("/hang");
  EXPECT_EQ(AnonLoadOutcome::kFailed, page.outcome);
  EXPECT_EQ(0, page.http_status);
  EXPECT_GE(base::TimeTicks::Now() - start, AnonPageLoader::kTimeout);
}

// Each load has a cookie jar of its own, which it shares with neither the
// user's web views nor other loads.
TEST_F(AnonPageLoaderTest, KeepsCookiesToItself) {
  // Within one load, a cookie the site sets is sent back...
  AnonPage first = Load("/set-session");
  ASSERT_EQ(AnonLoadOutcome::kLoaded, first.outcome);
  EXPECT_NE(std::string::npos, first.signals.text.find("cookie=session=1"))
      << first.signals.text;

  // ...but not in the next load...
  AnonPage second = Load("/echo");
  ASSERT_EQ(AnonLoadOutcome::kLoaded, second.outcome);
  EXPECT_NE(std::string::npos, second.signals.text.find("cookie=none"))
      << second.signals.text;

  // ...and it never reaches the default store that the user's tabs use.
  base::RunLoop run_loop;
  base::RepeatingClosure quit = run_loop.QuitClosure();
  __block bool found = false;
  [WKWebsiteDataStore.defaultDataStore.httpCookieStore
      getAllCookies:^(NSArray<NSHTTPCookie*>* cookies) {
        for (NSHTTPCookie* cookie in cookies) {
          if ([cookie.name isEqualToString:@"session"]) {
            found = true;
          }
        }
        quit.Run();
      }];
  run_loop.Run();
  EXPECT_FALSE(found);
}

TEST_F(AnonPageLoaderTest, DeletingStopsTheLoad) {
  AnonPageLoader::Params params;
  params.url = Url("/hang");
  bool called = false;
  auto loader = std::make_unique<AnonPageLoader>(
      params, base::BindOnce([](bool* called, AnonPage) { *called = true; },
                             &called));
  loader->Start();
  base::RunLoop().RunUntilIdle();
  loader.reset();
  task_environment_.RunUntilIdle();
  EXPECT_FALSE(called);
}

}  // namespace
