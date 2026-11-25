#import "ios/chrome/browser/jatter/analytics/jatter_analytics_tab_helper.h"

#import "ios/chrome/browser/jatter/analytics/jatter_analytics_service.h"
#import "ios/chrome/browser/jatter/analytics/jatter_analytics_service_factory.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/web/public/navigation/navigation_context.h"
#import "ios/web/public/web_state.h"

JatterAnalyticsTabHelper::JatterAnalyticsTabHelper(web::WebState* web_state)
    : web_state_(web_state) {
  web_state_->AddObserver(this);
}

JatterAnalyticsTabHelper::~JatterAnalyticsTabHelper() {
  if (web_state_) {
    web_state_->RemoveObserver(this);
    web_state_ = nullptr;
  }
}

void JatterAnalyticsTabHelper::DidFinishNavigation(
    web::WebState* web_state,
    web::NavigationContext* navigation_context) {
  // Only track committed, primary main-frame navigations (ignore subframes, 
  // anchor/fragment navigations, and error pages)
  if (!navigation_context->HasCommitted() || 
      navigation_context->IsSameDocument() ||
      navigation_context->GetError()) {
    return;
  }

  ProfileIOS* profile = ProfileIOS::FromBrowserState(web_state->GetBrowserState());
  if (JatterAnalyticsService* service = JatterAnalyticsServiceFactory::GetForProfile(profile)) {
    service->RecordNavigationEvent();
  }
}

void JatterAnalyticsTabHelper::WebStateDestroyed(web::WebState* web_state) {
  web_state_->RemoveObserver(this);
  web_state_ = nullptr;
}