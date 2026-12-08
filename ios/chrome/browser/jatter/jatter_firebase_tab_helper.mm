// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/jatter/jatter_firebase_tab_helper.h"

#import "base/functional/bind.h"
#import "base/logging.h"
#import "ios/chrome/browser/jatter/jatter_firebase_client.h"
#import "ios/chrome/browser/jatter/jatter_firebase_client_factory.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"
#import "ios/web/public/navigation/navigation_context.h"
#import "ios/web/public/navigation/navigation_item.h"
#import "ios/web/public/navigation/navigation_manager.h"
#import "ios/web/public/web_state.h"

JatterFirebaseTabHelper::JatterFirebaseTabHelper(web::WebState* web_state)
    : web_state_(web_state) {
  web_state_->AddObserver(this);
  if (web_state_->IsVisible()) {
    last_active_time_ = base::TimeTicks::Now();
  }
}

JatterFirebaseTabHelper::~JatterFirebaseTabHelper() {
  if (web_state_) {
    web_state_->RemoveObserver(this);
    web_state_ = nullptr;
  }
}

void JatterFirebaseTabHelper::DidFinishNavigation(
    web::WebState* web_state,
    web::NavigationContext* navigation_context) {
  
  if (!navigation_context->HasCommitted() || 
      navigation_context->IsSameDocument() ||
      navigation_context->GetError() ||
      !navigation_context->GetUrl().SchemeIsHTTPOrHTTPS()) {
    return;
  }

  // Final flush for the document the user is permanently leaving
  FlushToNetwork(/*is_final_flush=*/true);

  accumulated_duration_ = base::TimeDelta();
  
  web::NavigationItem* item = web_state->GetNavigationManager()->GetLastCommittedItem();
  if (item) {
    // iOS History maps visits directly to the NavigationItem's timestamp
    current_nav_entry_id_ = navigation_context->GetNavigationId();
  
    NSLog(@"[Jatter-Debug] iOS TabHelper: New NavID captured: %lld | URL: %s", 
            current_nav_entry_id_, navigation_context->GetUrl().spec().c_str());
  } else {
    current_nav_entry_id_ = 0;
    LOG(WARNING) << "[Jatter-Debug] iOS TabHelper: No NavigationItem found. Cannot capture NavID.";
  }

  if (web_state->IsVisible()) {
    last_active_time_ = base::TimeTicks::Now();
  } else {
    last_active_time_ = base::TimeTicks();
  }
}

void JatterFirebaseTabHelper::WasShown(web::WebState* web_state) {
  last_active_time_ = base::TimeTicks::Now();
  debounce_timer_.Stop();
  NSLog(@"[Jatter-Debug] iOS TabHelper: Tab shown, debounce stopped.");
}

void JatterFirebaseTabHelper::WasHidden(web::WebState* web_state) {
  if (!last_active_time_.is_null()) {
    accumulated_duration_ += base::TimeTicks::Now() - last_active_time_;
    last_active_time_ = base::TimeTicks(); 
  }

  NSLog(@"[Jatter-Debug] iOS TabHelper: Tab hidden. Accumulated: %fs. Starting 2m debounce.", 
        accumulated_duration_.InMicroseconds() / 1000000.0);
  
  debounce_timer_.Start(
      FROM_HERE, base::Minutes(2), 
      base::BindOnce(&JatterFirebaseTabHelper::FlushToNetwork, base::Unretained(this), /*is_final_flush=*/false));
}

void JatterFirebaseTabHelper::WebStateDestroyed(web::WebState* web_state) {
  if (!last_active_time_.is_null()) {
    accumulated_duration_ += base::TimeTicks::Now() - last_active_time_;
    last_active_time_ = base::TimeTicks();
  }
  
  debounce_timer_.Stop();
  FlushToNetwork(/*is_final_flush=*/true);
  
  web_state_->RemoveObserver(this);
  web_state_ = nullptr;
}

void JatterFirebaseTabHelper::FlushToNetwork(bool is_final_flush) {
  if (current_nav_entry_id_ == 0 || accumulated_duration_.is_zero()) {
    return;
  }

  ProfileIOS* profile = ProfileIOS::FromBrowserState(web_state_->GetBrowserState());
  if (!profile || profile->IsOffTheRecord()) {
    return;
  }

  LOG(INFO) << "[Jatter-Debug] iOS TabHelper: Flushing NavID " << current_nav_entry_id_ 
            << " | Duration: " << (accumulated_duration_.InMicroseconds() / 1000000.0) 
            << "s | is_final_flush: " << is_final_flush;

  JatterFirebaseClient* client = JatterFirebaseClientFactory::GetForProfile(profile);
  if (client) {
    client->UpdateActiveDuration(profile, 
                                 current_nav_entry_id_, 
                                 accumulated_duration_.InMicroseconds(), 
                                 is_final_flush);
  }
}
