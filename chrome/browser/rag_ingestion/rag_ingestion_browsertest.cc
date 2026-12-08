// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// End-to-end checks of login-gated page detection: a test server answers
// differently with and without a session cookie, the way real sites do, and
// each test waits for the tab helper's verdict. Then checks that the site
// permissions copied here stay in step with the backend's, which a fake
// backend answers for.

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "base/base64url.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/synchronization/lock.h"
#include "base/test/run_until.h"
#include "base/test/test_future.h"
#include "base/thread_annotations.h"
#include "base/values.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/jatter/jatter_token_storage.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/rag_ingestion/rag_ingestion_service.h"
#include "chrome/browser/rag_ingestion/rag_ingestion_service_factory.h"
#include "chrome/browser/rag_ingestion/rag_ingestion_tab_helper.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/prefs/pref_service.h"
#include "components/rag_ingestion/core/auth_wall_classifier.h"
#include "components/rag_ingestion/core/permission_sync.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/test_utils.h"
#include "content/public/test/url_loader_interceptor.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/resource_request_body.h"
#include "testing/gmock/include/gmock/gmock.h"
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
    return RagIngestionServiceFactory::GetForProfile(browser()->GetProfile());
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
  BrowserWindowInterface* incognito = CreateIncognitoBrowser();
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

// ===========================================================================
// Keeping the site permissions in step with the backend
// ===========================================================================

using UserPermission = RagIngestionService::UserPermission;
using BackendStatus = RagIngestionService::BackendStatus;
using ::testing::ElementsAre;

std::string BodyOf(const network::ResourceRequest& request) {
  std::string body;
  if (!request.request_body) {
    return body;
  }
  for (const network::DataElement& element :
       *request.request_body->elements()) {
    if (element.type() == network::DataElement::Tag::kBytes) {
      body += element.As<network::DataElementBytes>().AsStringPiece();
    }
  }
  return body;
}

std::string FormField(const std::string& body, const std::string& name) {
  const std::string start = base::StrCat({"name=\"", name, "\"\r\n\r\n"});
  size_t begin = body.find(start);
  if (begin == std::string::npos) {
    return std::string();
  }
  begin += start.size();
  return body.substr(begin, body.find("\r\n", begin) - begin);
}

std::string JsonField(const std::string& body, const std::string& name) {
  std::optional<base::Value> json =
      base::JSONReader::Read(body, base::JSON_PARSE_RFC);
  const std::string* field =
      json && json->is_dict() ? json->GetDict().FindString(name) : nullptr;
  return field ? *field : std::string();
}

std::string ToJson(const base::DictValue& dict) {
  std::string json;
  base::JSONWriter::Write(dict, &json);
  return json;
}

// An ID token for `uid`, which is all the browser reads of one.
std::string FakeIdToken(const std::string& uid) {
  std::string header;
  std::string payload;
  base::Base64UrlEncode(R"({"alg":"none"})",
                        base::Base64UrlEncodePolicy::OMIT_PADDING, &header);
  base::Base64UrlEncode(base::StrCat({R"({"user_id":")", uid, R"("})"}),
                        base::Base64UrlEncodePolicy::OMIT_PADDING, &payload);
  return base::StrCat({header, ".", payload, ".signature"});
}

// The Jatter backend's site permissions and the uploads it receives. Answers
// the browser as the real one does, keeping one permission per site.
class FakeBackend {
 public:
  FakeBackend()
      : interceptor_(base::BindRepeating(&FakeBackend::Intercept,
                                         base::Unretained(this))) {}

  // As the web app sets it. "undecided" removes the site.
  void SetPermission(const GURL& url, const std::string& permission) {
    base::AutoLock lock(lock_);
    if (permission == "undecided") {
      permissions_.erase(SiteKey(url));
    } else {
      permissions_[SiteKey(url)] = permission;
    }
  }

  std::string GetPermission(const GURL& url) {
    base::AutoLock lock(lock_);
    auto it = permissions_.find(SiteKey(url));
    return it == permissions_.end() ? "undecided" : it->second;
  }

  // The permissions the browser recorded for the site, in order.
  std::vector<std::string> GetWrites(const GURL& url) {
    base::AutoLock lock(lock_);
    return writes_[SiteKey(url)];
  }

  // Sent permissions, recorded or not.
  int write_attempts() {
    base::AutoLock lock(lock_);
    return write_attempts_;
  }

  // As when the backend is unreachable.
  void SetFailWrites(bool fail) {
    base::AutoLock lock(lock_);
    fail_writes_ = fail;
  }

  std::vector<GURL> GetUploads() {
    base::AutoLock lock(lock_);
    return uploads_;
  }

 private:
  // The backend's normalizeUrl(): one site for its http, https and www.
  // addresses, and for ports 80 and 443.
  static std::string SiteKey(const GURL& url) {
    std::string host(url.host());
    if (base::StartsWith(host, "www.")) {
      host = host.substr(4);
    }
    if (url.has_port() && url.port() != "80" && url.port() != "443") {
      base::StrAppend(&host, {":", url.port()});
    }
    return host;
  }

  // Runs on the UI or the IO thread.
  bool Intercept(content::URLLoaderInterceptor::RequestParams* params) {
    const GURL& url = params->url_request.url;
    if (!base::EndsWith(url.host(), ".cloudfunctions.net")) {
      return false;
    }
    const std::string body = BodyOf(params->url_request);
    const std::string endpoint = url.ExtractFileName();
    std::string status = "200 OK";
    std::string response = "{}";
    {
      base::AutoLock lock(lock_);
      if (endpoint == "getIngestionPermission") {
        const std::string site = SiteKey(GURL(JsonField(body, "url")));
        auto it = permissions_.find(site);
        base::DictValue answer;
        answer.Set("siteId", it == permissions_.end() ? "" : site);
        answer.Set("permission",
                   it == permissions_.end() ? "undecided" : it->second);
        answer.Set("canonicalHost", site);
        answer.Set("canPrompt", true);
        response = ToJson(answer);
      } else if (endpoint == "setIngestionPermission") {
        ++write_attempts_;
        if (fail_writes_) {
          status = "503 Service Unavailable";
          response = R"({"error":"unavailable"})";
        } else {
          const std::string site = SiteKey(GURL(JsonField(body, "url")));
          const std::string permission = JsonField(body, "permission");
          writes_[site].push_back(permission);
          if (permission == "undecided") {
            permissions_.erase(site);
          } else {
            permissions_[site] = permission;
          }
          response = ToJson(base::DictValue().Set("siteId", site));
        }
      } else if (endpoint == "ingestDocument") {
        uploads_.emplace_back(FormField(body, "sourceUrl"));
        response = R"({"documentId":"d","textRecords":[]})";
      }
    }
    content::URLLoaderInterceptor::WriteResponse(
        base::StrCat(
            {"HTTP/1.1 ", status, "\nContent-Type: application/json\n\n"}),
        response, params->client.get());
    return true;
  }

  base::Lock lock_;
  std::map<std::string, std::string> permissions_ GUARDED_BY(lock_);
  std::map<std::string, std::vector<std::string>> writes_ GUARDED_BY(lock_);
  int write_attempts_ GUARDED_BY(lock_) = 0;
  bool fail_writes_ GUARDED_BY(lock_) = false;
  std::vector<GURL> uploads_ GUARDED_BY(lock_);

  content::URLLoaderInterceptor interceptor_;
};

class RagIngestionPermissionSyncBrowserTest : public RagIngestionBrowserTest {
 protected:
  void SetUpInProcessBrowserTestFixture() override {
    RagIngestionBrowserTest::SetUpInProcessBrowserTestFixture();
    // From the start: choices left from a PRE_ test are sent at startup.
    backend_ = std::make_unique<FakeBackend>();
  }

  void SetUpOnMainThread() override {
    RagIngestionBrowserTest::SetUpOnMainThread();
    SignInToJatter("alice");
  }

  void TearDownOnMainThread() override {
    backend_.reset();
    RagIngestionBrowserTest::TearDownOnMainThread();
  }

  void SignInToJatter(const std::string& uid) {
    JatterTokenStorage::GetOrCreate(browser()->GetProfile())
        ->SetTokens(FakeIdToken(uid), "refresh-" + uid);
  }

  // Whether the backend has confirmed every choice made here.
  bool AllSent() {
    return browser()
        ->GetProfile()
        ->GetPrefs()
        ->GetDict(rag_ingestion::kPendingPermissionWritesPref)
        .empty();
  }

  UserPermission Local(const GURL& url) {
    return service()->GetUserPermission(url);
  }

  RagIngestionService::BackendPermissionInfo AskBackend(const GURL& url) {
    base::test::TestFuture<RagIngestionService::BackendPermissionInfo> answer;
    service()->CheckBackendStatus(url, answer.GetCallback());
    return answer.Get();
  }

  void UploadPdf(const GURL& url) {
    service()->StartDocumentIngestion(url, "Statement", "%PDF-1.4 text",
                                      "application/pdf", "statement.pdf");
  }

  std::unique_ptr<FakeBackend> backend_;
};

// A site removed in the web app is undecided again here, not still allowed.
IN_PROC_BROWSER_TEST_F(RagIngestionPermissionSyncBrowserTest,
                       SiteRemovedInWebAppIsUndecided) {
  const GURL url("https://mail.example/inbox");
  service()->SetUserPermission(url, UserPermission::kGranted);
  ASSERT_TRUE(base::test::RunUntil([&] { return AllSent(); }));
  EXPECT_EQ("allowed", backend_->GetPermission(url));

  backend_->SetPermission(url, "undecided");
  EXPECT_EQ(BackendStatus::kUnknown, AskBackend(url).status);
  EXPECT_EQ(UserPermission::kUndecided, Local(url));
}

IN_PROC_BROWSER_TEST_F(RagIngestionPermissionSyncBrowserTest,
                       BackendChangesAreCopied) {
  const GURL url("https://mail.example/inbox");
  backend_->SetPermission(url, "denied");
  EXPECT_EQ(BackendStatus::kKnownBlocked, AskBackend(url).status);
  EXPECT_EQ(UserPermission::kDenied, Local(url));
  // Copying the backend's answer doesn't send it back.
  content::RunAllTasksUntilIdle();
  EXPECT_EQ(0, backend_->write_attempts());
}

// The backend's answer predates a choice it hasn't confirmed: the choice
// stands, and is sent again after a restart.
IN_PROC_BROWSER_TEST_F(RagIngestionPermissionSyncBrowserTest,
                       PRE_UnconfirmedChoiceOutlivesBackendAnswer) {
  const GURL url("https://mail.example/inbox");
  backend_->SetPermission(url, "allowed");
  backend_->SetFailWrites(true);
  service()->SetUserPermission(url, UserPermission::kDenied);
  ASSERT_TRUE(base::test::RunUntil([&] { return backend_->write_attempts(); }));

  EXPECT_EQ(BackendStatus::kKnownBlocked, AskBackend(url).status);
  EXPECT_EQ(UserPermission::kDenied, Local(url));
  EXPECT_FALSE(AllSent());
}

IN_PROC_BROWSER_TEST_F(RagIngestionPermissionSyncBrowserTest,
                       UnconfirmedChoiceOutlivesBackendAnswer) {
  const GURL url("https://mail.example/inbox");
  ASSERT_TRUE(base::test::RunUntil([&] { return AllSent(); }));
  EXPECT_EQ("denied", backend_->GetPermission(url));
  EXPECT_EQ(UserPermission::kDenied, Local(url));
}

// Allowing waits for the site's name and icon. Denying meanwhile still ends
// with the backend denying.
IN_PROC_BROWSER_TEST_F(RagIngestionPermissionSyncBrowserTest,
                       ChoicesReachBackendInOrder) {
  const GURL url("https://mail.example/inbox");
  service()->SetUserPermission(url, UserPermission::kGranted);
  service()->SetUserPermission(url, UserPermission::kDenied);
  ASSERT_TRUE(base::test::RunUntil([&] { return AllSent(); }));
  EXPECT_THAT(backend_->GetWrites(url), ElementsAre("allowed", "denied"));
  EXPECT_EQ("denied", backend_->GetPermission(url));
  EXPECT_EQ(UserPermission::kDenied, Local(url));
}

// A PDF of a site denied in the web app since it was allowed here isn't
// uploaded, and the copy here follows.
IN_PROC_BROWSER_TEST_F(RagIngestionPermissionSyncBrowserTest,
                       NoUploadForSiteTheBackendDenies) {
  const GURL allowed("https://docs.example/report.pdf");
  const GURL denied("https://bank.example/statement.pdf");
  service()->SetUserPermission(allowed, UserPermission::kGranted);
  service()->SetUserPermission(denied, UserPermission::kGranted);
  ASSERT_TRUE(base::test::RunUntil([&] { return AllSent(); }));
  backend_->SetPermission(denied, "denied");

  UploadPdf(denied);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return Local(denied) == UserPermission::kDenied; }));
  UploadPdf(allowed);
  ASSERT_TRUE(
      base::test::RunUntil([&] { return !backend_->GetUploads().empty(); }));
  content::RunAllTasksUntilIdle();
  EXPECT_THAT(backend_->GetUploads(), ElementsAre(allowed));
}

// An upload right after allowing a site waits for the backend to have it.
IN_PROC_BROWSER_TEST_F(RagIngestionPermissionSyncBrowserTest,
                       UploadWaitsForAllow) {
  const GURL url("https://docs.example/report.pdf");
  service()->SetUserPermission(url, UserPermission::kGranted);
  UploadPdf(url);
  ASSERT_TRUE(
      base::test::RunUntil([&] { return !backend_->GetUploads().empty(); }));
  EXPECT_THAT(backend_->GetWrites(url), ElementsAre("allowed"));
  EXPECT_THAT(backend_->GetUploads(), ElementsAre(url));
}

IN_PROC_BROWSER_TEST_F(RagIngestionPermissionSyncBrowserTest,
                       AnotherUsersPermissionsAreForgotten) {
  const GURL mail("https://mail.example/inbox");
  const GURL news("https://news.example/");
  service()->SetUserPermission(mail, UserPermission::kDenied);
  ASSERT_TRUE(base::test::RunUntil([&] { return AllSent(); }));

  // A new token for the same user changes nothing.
  SignInToJatter("alice");
  content::RunAllTasksUntilIdle();
  EXPECT_EQ(UserPermission::kDenied, Local(mail));

  // A choice the backend hasn't confirmed when another user signs in isn't
  // sent as theirs.
  backend_->SetFailWrites(true);
  service()->SetUserPermission(news, UserPermission::kGranted);
  SignInToJatter("bob");
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return Local(mail) == UserPermission::kUndecided; }));
  EXPECT_EQ(UserPermission::kUndecided, Local(news));
  EXPECT_TRUE(AllSent());
  backend_->SetFailWrites(false);
  content::RunAllTasksUntilIdle();
  EXPECT_EQ("undecided", backend_->GetPermission(news));
}

IN_PROC_BROWSER_TEST_F(RagIngestionPermissionSyncBrowserTest,
                       AddressesOfASiteShareOnePermission) {
  service()->SetUserPermission(GURL("http://www.shop.example/cart"),
                               UserPermission::kDenied);
  EXPECT_EQ(UserPermission::kDenied, Local(GURL("https://shop.example/")));
  EXPECT_EQ(UserPermission::kDenied,
            Local(GURL("https://www.shop.example:443/account")));
  EXPECT_EQ(UserPermission::kUndecided,
            Local(GURL("https://mail.shop.example/")));
  ASSERT_TRUE(base::test::RunUntil([&] { return AllSent(); }));
  EXPECT_EQ("denied", backend_->GetPermission(GURL("https://shop.example/")));
}

// A setting under another address of the site, as an earlier version or the
// site settings page made, is moved to the site's own.
IN_PROC_BROWSER_TEST_F(RagIngestionPermissionSyncBrowserTest,
                       SettingUnderAnotherAddressIsMoved) {
  HostContentSettingsMap* map =
      HostContentSettingsMapFactory::GetForProfile(browser()->GetProfile());
  map->SetContentSettingDefaultScope(GURL("http://www.old.example/"), GURL(),
                                     ContentSettingsType::RAG_INGESTION,
                                     CONTENT_SETTING_BLOCK);
  EXPECT_EQ(UserPermission::kDenied, Local(GURL("https://old.example/")));
  for (const ContentSettingPatternSource& rule :
       map->GetSettingsForOneType(ContentSettingsType::RAG_INGESTION)) {
    EXPECT_EQ(std::string::npos, rule.primary_pattern.ToString().find("www."))
        << rule.primary_pattern.ToString();
  }
  ASSERT_TRUE(base::test::RunUntil([&] { return AllSent(); }));
  EXPECT_EQ("denied", backend_->GetPermission(GURL("https://old.example/")));
}

}  // namespace
