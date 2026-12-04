// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/jatter/rag_ingestion_anon_loader.h"

#import <WebKit/WebKit.h>

#import <memory>
#import <utility>

#import "base/apple/foundation_util.h"
#import "base/functional/bind.h"
#import "base/memory/raw_ptr.h"
#import "base/strings/sys_string_conversions.h"
#import "base/task/sequenced_task_runner.h"
#import "ios/web/public/js_messaging/web_view_js_utils.h"
#import "net/base/apple/http_response_headers_util.h"
#import "net/base/apple/url_conversions.h"
#import "net/http/http_response_headers.h"
#import "url/url_constants.h"

using rag_ingestion::AnonLoadOutcome;

namespace {

// Allows a navigation without letting it open another app through a
// universal link: a page loaded in the background mustn't launch anything.
// The value ios/web uses for the same purpose.
const WKNavigationActionPolicy kAllowWithoutOpeningApps =
    static_cast<WKNavigationActionPolicy>(WKNavigationActionPolicyAllow + 2);

bool IsWebUrl(const GURL& url) {
  return url.SchemeIsHTTPOrHTTPS() || url.SchemeIs(url::kAboutScheme) ||
         url.SchemeIs(url::kDataScheme) || url.SchemeIsBlob();
}

bool IsHttpAuthChallenge(NSURLAuthenticationChallenge* challenge) {
  NSString* method = challenge.protectionSpace.authenticationMethod;
  return [method isEqualToString:NSURLAuthenticationMethodHTTPBasic] ||
         [method isEqualToString:NSURLAuthenticationMethodHTTPDigest] ||
         [method isEqualToString:NSURLAuthenticationMethodNTLM] ||
         [method isEqualToString:NSURLAuthenticationMethodNegotiate];
}

}  // namespace

// Passes the hidden web view's navigation events to its AnonPageLoader.
@interface RagIngestionAnonPageDelegate : NSObject <WKNavigationDelegate>
- (instancetype)initWithLoader:(AnonPageLoader*)loader;
// Stops passing events on, for a loader that is going away.
- (void)disconnect;
@end

@implementation RagIngestionAnonPageDelegate {
  raw_ptr<AnonPageLoader> _loader;
}

- (instancetype)initWithLoader:(AnonPageLoader*)loader {
  if ((self = [super init])) {
    _loader = loader;
  }
  return self;
}

- (void)disconnect {
  _loader = nullptr;
}

- (void)webView:(WKWebView*)webView
    decidePolicyForNavigationAction:(WKNavigationAction*)action
                    decisionHandler:
                        (void (^)(WKNavigationActionPolicy))decisionHandler {
  const GURL url = net::GURLWithNSURL(action.request.URL);
  // Nothing opens a new window, another app or a non-web URL.
  if (!_loader || !action.targetFrame || !IsWebUrl(url)) {
    decisionHandler(WKNavigationActionPolicyCancel);
    return;
  }
  if (action.targetFrame.isMainFrame) {
    if (!url.SchemeIsHTTPOrHTTPS()) {
      decisionHandler(WKNavigationActionPolicyCancel);
      return;
    }
    _loader->OnMainFrameNavigation(url);
  }
  decisionHandler(kAllowWithoutOpeningApps);
}

- (void)webView:(WKWebView*)webView
    decidePolicyForNavigationResponse:(WKNavigationResponse*)response
                      decisionHandler:(void (^)(WKNavigationResponsePolicy))
                                          decisionHandler {
  if (_loader && response.forMainFrame) {
    NSHTTPURLResponse* http =
        [response.response isKindOfClass:[NSHTTPURLResponse class]]
            ? static_cast<NSHTTPURLResponse*>(response.response)
            : nil;
    _loader->OnMainFrameResponse(http);
    if (!response.canShowMIMEType) {
      // A download: nothing to read.
      decisionHandler(WKNavigationResponsePolicyCancel);
      _loader->OnDownload();
      return;
    }
  }
  decisionHandler(WKNavigationResponsePolicyAllow);
}

- (void)webView:(WKWebView*)webView
    didReceiveAuthenticationChallenge:(NSURLAuthenticationChallenge*)challenge
                    completionHandler:
                        (void (^)(NSURLSessionAuthChallengeDisposition,
                                  NSURLCredential*))completionHandler {
  if (!IsHttpAuthChallenge(challenge)) {
    // TLS and the like.
    completionHandler(NSURLSessionAuthChallengePerformDefaultHandling, nil);
    return;
  }
  // HTTP authentication for the document itself says all there is to say;
  // for something on an already-loaded page, nothing.
  if (_loader && _loader->IsNavigationPending()) {
    _loader->OnHttpAuthChallenge();
  }
  completionHandler(NSURLSessionAuthChallengeCancelAuthenticationChallenge,
                    nil);
}

- (void)webView:(WKWebView*)webView
    didReceiveServerRedirectForProvisionalNavigation:(WKNavigation*)navigation {
  if (_loader) {
    _loader->OnUrlChanged(net::GURLWithNSURL(webView.URL));
  }
}

- (void)webView:(WKWebView*)webView
    didCommitNavigation:(WKNavigation*)navigation {
  if (_loader) {
    _loader->OnUrlChanged(net::GURLWithNSURL(webView.URL));
    _loader->OnCommitted();
  }
}

- (void)webView:(WKWebView*)webView
    didFailProvisionalNavigation:(WKNavigation*)navigation
                       withError:(NSError*)error {
  if (_loader) {
    _loader->OnFailedBeforeCommit(error);
  }
}

- (void)webViewWebContentProcessDidTerminate:(WKWebView*)webView {
  if (_loader) {
    _loader->OnContentProcessGone();
  }
}

// Client-side routes (history.pushState and replaceState) change the URL
// without a navigation: an app that sends anonymous visitors to /login says
// as much as a server redirect.
- (void)observeValueForKeyPath:(NSString*)keyPath
                      ofObject:(id)object
                        change:(NSDictionary<NSKeyValueChangeKey, id>*)change
                       context:(void*)context {
  WKWebView* webView = base::apple::ObjCCast<WKWebView>(object);
  if (_loader && webView && [keyPath isEqualToString:@"URL"] && webView.URL) {
    _loader->OnUrlChanged(net::GURLWithNSURL(webView.URL));
  }
}

@end

AnonPageLoader::Params::Params() = default;
AnonPageLoader::Params::Params(const Params&) = default;
AnonPageLoader::Params& AnonPageLoader::Params::operator=(const Params&) =
    default;
AnonPageLoader::Params::~Params() = default;

AnonPageLoader::AnonPageLoader(Params params, Callback callback)
    : params_(std::move(params)), callback_(std::move(callback)) {}

AnonPageLoader::~AnonPageLoader() {
  finished_ = true;
  TearDown();
}

void AnonPageLoader::Start() {
  WKWebViewConfiguration* configuration = [[WKWebViewConfiguration alloc] init];
  // A store of its own, in memory only: no cookies or storage of the user's,
  // and nothing left behind.
  configuration.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
  configuration.mediaTypesRequiringUserActionForPlayback =
      WKAudiovisualMediaTypeAll;
  configuration.allowsInlineMediaPlayback = YES;
  configuration.allowsPictureInPictureMediaPlayback = NO;
  configuration.allowsAirPlayForMediaPlayback = NO;
  configuration.dataDetectorTypes = WKDataDetectorTypeNone;
  configuration.preferences.javaScriptCanOpenWindowsAutomatically = NO;

  web_view_ = [[WKWebView alloc]
      initWithFrame:CGRectMake(0, 0, params_.viewport_width,
                               params_.viewport_height)
      configuration:configuration];
  if (!params_.user_agent.empty()) {
    web_view_.customUserAgent = base::SysUTF8ToNSString(params_.user_agent);
  }
  delegate_ = [[RagIngestionAnonPageDelegate alloc] initWithLoader:this];
  web_view_.navigationDelegate = delegate_;
  [web_view_ addObserver:delegate_
              forKeyPath:@"URL"
                 options:NSKeyValueObservingOptionNew
                 context:nullptr];
  observing_url_ = true;

  timeout_.Start(FROM_HERE, kTimeout,
                 base::BindOnce(&AnonPageLoader::OnTimeout,
                                base::Unretained(this)));
  [web_view_ loadRequest:[NSURLRequest
                             requestWithURL:net::NSURLWithGURL(params_.url)]];
}

void AnonPageLoader::AppendToChain(const GURL& url) {
  if (!url.is_valid()) {
    return;
  }
  if (result_.url_chain.empty() || result_.url_chain.back() != url) {
    result_.url_chain.push_back(url);
  }
}

void AnonPageLoader::OnMainFrameNavigation(const GURL& url) {
  if (finished_) {
    return;
  }
  navigation_pending_ = true;
  AppendToChain(url);
}

void AnonPageLoader::OnUrlChanged(const GURL& url) {
  if (!finished_) {
    AppendToChain(url);
  }
}

void AnonPageLoader::OnMainFrameResponse(NSHTTPURLResponse* response) {
  if (finished_) {
    return;
  }
  result_.http_status = 0;
  result_.www_authenticate = false;
  result_.bot_protection = rag_ingestion::BotProtection::kNone;
  if (!response) {
    return;
  }
  scoped_refptr<net::HttpResponseHeaders> headers =
      net::CreateHeadersFromNSHTTPURLResponse(response);
  result_.http_status = headers->response_code();
  result_.www_authenticate = headers->HasHeader("www-authenticate");
  result_.bot_protection = rag_ingestion::DetectBotProtection(*headers);
}

void AnonPageLoader::OnHttpAuthChallenge() {
  if (finished_) {
    return;
  }
  // The browser would ask for a user name and password here.
  if (!result_.http_status) {
    result_.http_status = 401;
  }
  result_.www_authenticate = true;
  Finish(AnonLoadOutcome::kNoText);
}

void AnonPageLoader::OnDownload() {
  Finish(AnonLoadOutcome::kFailed);
}

void AnonPageLoader::OnCommitted() {
  if (finished_) {
    return;
  }
  committed_ = true;
  navigation_pending_ = false;
  ++document_;
  tracker_ = std::make_unique<rag_ingestion::TextSettleTracker>();
  probe_timer_.Stop();
  Probe(document_);
}

void AnonPageLoader::OnFailedBeforeCommit(NSError* error) {
  navigation_pending_ = false;
  // A later navigation that fails, such as a page trying to open an app,
  // leaves the document that's there to be read.
  if (!committed_) {
    Finish(result_.http_status ? AnonLoadOutcome::kNoText
                               : AnonLoadOutcome::kFailed);
  }
}

void AnonPageLoader::OnContentProcessGone() {
  Finish(result_.http_status ? AnonLoadOutcome::kNoText
                             : AnonLoadOutcome::kFailed);
}

void AnonPageLoader::Probe(int document) {
  if (finished_ || document != document_) {
    return;
  }
  Evaluate(rag_ingestion::kProbeScript, document, &AnonPageLoader::OnProbed);
}

void AnonPageLoader::OnProbed(int document, const base::Value& result) {
  if (finished_ || document != document_) {
    return;
  }
  if (tracker_->OnProbe(result)) {
    Extract(document);
    return;
  }
  probe_timer_.Start(
      FROM_HERE, rag_ingestion::TextSettleTracker::kProbeInterval,
      base::BindOnce(&AnonPageLoader::Probe, base::Unretained(this), document));
}

void AnonPageLoader::Extract(int document) {
  Evaluate(rag_ingestion::kExtractScript, document,
           &AnonPageLoader::OnExtracted);
}

void AnonPageLoader::OnExtracted(int document, const base::Value& result) {
  if (finished_ || document != document_) {
    return;
  }
  if (!result.is_dict()) {
    // The document went away, most likely for a client-side redirect: wait
    // for the next one, or the timeout.
    return;
  }
  result_.signals = rag_ingestion::ParsePageSignals(result);
  Finish(AnonLoadOutcome::kLoaded);
}

void AnonPageLoader::Evaluate(
    const char16_t* script,
    int document,
    void (AnonPageLoader::*method)(int, const base::Value&)) {
  if (!web_view_) {
    return;
  }
  base::WeakPtr<AnonPageLoader> weak = weak_factory_.GetWeakPtr();
  // Not the page's own world: the page can neither see nor change the
  // script.
  [web_view_ evaluateJavaScript:base::SysUTF16ToNSString(script)
                        inFrame:nil
                 inContentWorld:WKContentWorld.defaultClientWorld
              completionHandler:^(id result, NSError* error) {
                if (!weak) {
                  return;
                }
                std::unique_ptr<base::Value> value =
                    error ? nullptr : web::ValueResultFromWKResult(result);
                const base::Value none;
                ((*weak).*method)(document, value ? *value : none);
              }];
}

void AnonPageLoader::OnTimeout() {
  Finish(result_.http_status ? AnonLoadOutcome::kNoText
                             : AnonLoadOutcome::kFailed);
}

void AnonPageLoader::Finish(AnonLoadOutcome outcome) {
  if (finished_) {
    return;
  }
  finished_ = true;
  result_.outcome = outcome;
  timeout_.Stop();
  probe_timer_.Stop();
  TearDown();
  // Posted: this may run inside one of the web view's delegate calls, where
  // its owner can't delete it.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&AnonPageLoader::RunCallback, weak_factory_.GetWeakPtr()));
}

void AnonPageLoader::TearDown() {
  if (!web_view_) {
    return;
  }
  [delegate_ disconnect];
  if (observing_url_) {
    [web_view_ removeObserver:delegate_ forKeyPath:@"URL"];
    observing_url_ = false;
  }
  web_view_.navigationDelegate = nil;
  [web_view_ stopLoading];
  web_view_ = nil;
  delegate_ = nil;
}

void AnonPageLoader::RunCallback() {
  if (callback_) {
    std::move(callback_).Run(std::move(result_));
  }
}
