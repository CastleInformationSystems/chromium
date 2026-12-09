#import "ios/chrome/browser/jatter/first_run/jatter_susi_coordinator.h"

#import "base/scoped_observation.h"
#include "components/prefs/pref_service.h"
#import "ios/chrome/browser/first_run/public/first_run_screen_delegate.h"
#import "ios/chrome/browser/jatter/first_run/jatter_susi_view_controller.h"
#import "ios/chrome/browser/jatter/jatter_authorization_handler.h"
#import "ios/chrome/browser/jatter/jatter_environment.h"
#import "ios/chrome/browser/shared/model/browser/browser.h"
#import "ios/chrome/browser/shared/model/prefs/pref_names.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/chrome/common/ui/promo_style/promo_style_view_controller_delegate.h"
#import "ios/web/public/navigation/navigation_context.h"
#import "ios/web/public/navigation/navigation_manager.h"
#import "ios/web/public/web_state.h"
#import "ios/web/public/web_state_observer.h"
#include "net/base/url_util.h"

@class JatterSusiCoordinator;

// ---------------------------------------------------------
// C++ Observer Bridge
// ---------------------------------------------------------
class JatterSusiWebStateObserver : public web::WebStateObserver {
 public:
  JatterSusiWebStateObserver(web::WebState* web_state,
                             JatterSusiCoordinator* coordinator)
      : coordinator_(coordinator) {
    observation_.Observe(web_state);
  }

  void DidStartNavigation(web::WebState* web_state,
                          web::NavigationContext* navigation_context) override;

  void WebStateDestroyed(web::WebState* web_state) override {
    observation_.Reset();
  }

 private:
  __weak JatterSusiCoordinator* coordinator_;
  base::ScopedObservation<web::WebState, web::WebStateObserver> observation_{
      this};
};

// ---------------------------------------------------------
// Coordinator Implementation
// ---------------------------------------------------------
@interface JatterSusiCoordinator ()
// Expose internally for the C++ observer bridge
- (void)handleNavigationToURL:(const GURL&)url;
@end

@implementation JatterSusiCoordinator {
  JatterSusiViewController* _viewController;
  __weak id<FirstRunScreenDelegate> _delegate;
  std::unique_ptr<web::WebState> _webState;
  std::unique_ptr<JatterSusiWebStateObserver> _webStateObserver;
  BOOL _isFinishing;
}
@synthesize baseNavigationController = _baseNavigationController;

- (instancetype)initWithBaseNavigationController:
                    (UINavigationController*)navigationController
                                         browser:(Browser*)browser
                                        delegate:
                                            (id<FirstRunScreenDelegate>)delegate {
  if ((self = [super initWithBaseViewController:navigationController
                                        browser:browser])) {
    _baseNavigationController = navigationController;
    _delegate = delegate;
  }
  return self;
}

- (void)start {
  [super start];

  _viewController = [[JatterSusiViewController alloc] init];
  _viewController.delegate = self;
  _viewController.modalInPresentation = YES;

  BOOL animated = _baseNavigationController.topViewController != nil;
  [_baseNavigationController setViewControllers:@[ _viewController ]
                                       animated:animated];
}

- (void)stop {
  _webStateObserver.reset();
  _webState.reset();
  _viewController.delegate = nil;
  _viewController = nil;
  _delegate = nil;
  [super stop];
}

#pragma mark - PromoStyleViewControllerDelegate

- (void)didTapPrimaryActionButton {
  // 1. Create a raw Chromium WebState for the Auth flow
  web::WebState::CreateParams params(self.browser->GetProfile());
  _webState = web::WebState::Create(params);

  // 2. CRITICAL: Attach the Authorization Handler so JS messages are intercepted
  JatterAuthorizationHandler::CreateForWebState(_webState.get(),
                                                self.browser->GetProfile());

  // 3. Attach our observer to listen for the redirect
  _webStateObserver =
      std::make_unique<JatterSusiWebStateObserver>(_webState.get(), self);

  // 4. Reveal the web view over the native UI
  [_viewController showWebAuthContainer:_webState->GetView()];

  // 5. Load the dynamic Firebase URL
  std::string url_string =
      std::string(jatter::kAppUrl) + "/sign_in?fre=true&client=ios";
  GURL authUrl(url_string);
  web::NavigationManager::WebLoadParams loadParams(authUrl);
  _webState->GetNavigationManager()->LoadURLWithParams(loadParams);
}

- (void)didTapSecondaryActionButton {
  // "Stay Signed Out" - skip web auth and move to Step 3
  [self finishPresenting];
}

#pragma mark - Navigation Handling

// Called by the C++ Observer bridge when a URL starts loading
- (void)handleNavigationToURL:(const GURL&)url {
  if (_isFinishing) {
    return;
  }

  GURL baseApiUrl(jatter::kAppUrl);

  // Dynamically match the host (e.g. beacon-staging or production app)
  if (url.host() == baseApiUrl.host()) {
    if (url.path() == "/sign_in/complete" || url.path() == "/sign_in/cancel") {
      if (url.path() == "/sign_in/complete") {
        std::string is_subscriber_str;
        if (net::GetValueForKeyInQuery(url, "subscriber", &is_subscriber_str) &&
            is_subscriber_str == "true") {
          self.browser->GetProfile()->GetPrefs()->SetBoolean(
              prefs::kJatterIsPlusSubscriber, true);
        }
      }
      
      _isFinishing = YES;
      // Auth is done (or aborted). Tokens are already saved.
      // Advance the FRE to Step 3.
      // Defer teardown to the next run-loop tick so CRWJSNavigationHandler
      // finishes OnNavigationFinished before _webState is destroyed.
      __weak JatterSusiCoordinator* weakSelf = self;
      dispatch_async(dispatch_get_main_queue(), ^{
        [weakSelf finishPresenting];
      });
    }
  }
}

#pragma mark - Private

- (void)finishPresenting {
  // The delegate stops this coordinator at once (which clears `_delegate`).
  [_delegate firstRunScreenCoordinatorWantsToBeStopped:self];
}

@end

// ---------------------------------------------------------
// C++ Observer Method Implementation
// ---------------------------------------------------------
void JatterSusiWebStateObserver::DidStartNavigation(
    web::WebState* web_state,
    web::NavigationContext* navigation_context) {
  [coordinator_ handleNavigationToURL:navigation_context->GetUrl()];
}
