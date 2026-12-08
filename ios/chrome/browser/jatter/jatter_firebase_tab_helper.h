// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef IOS_CHROME_BROWSER_JATTER_JATTER_FIREBASE_TAB_HELPER_H_
#define IOS_CHROME_BROWSER_JATTER_JATTER_FIREBASE_TAB_HELPER_H_

#include "base/memory/raw_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "ios/web/public/web_state_observer.h"
#include "ios/web/public/web_state_user_data.h"

class JatterFirebaseTabHelper : public web::WebStateObserver,
                                public web::WebStateUserData<JatterFirebaseTabHelper> {
 public:
  ~JatterFirebaseTabHelper() override;

  JatterFirebaseTabHelper(const JatterFirebaseTabHelper&) = delete;
  JatterFirebaseTabHelper& operator=(const JatterFirebaseTabHelper&) = delete;

 private:
  explicit JatterFirebaseTabHelper(web::WebState* web_state);
  friend class web::WebStateUserData<JatterFirebaseTabHelper>;

  // web::WebStateObserver overrides:
  void DidFinishNavigation(web::WebState* web_state,
                           web::NavigationContext* navigation_context) override;
  void WasShown(web::WebState* web_state) override;
  void WasHidden(web::WebState* web_state) override;
  void WebStateDestroyed(web::WebState* web_state) override;

  void FlushToNetwork(bool is_final_flush);

  raw_ptr<web::WebState> web_state_ = nullptr;
  base::TimeTicks last_active_time_;
  base::TimeDelta accumulated_duration_;
  int64_t current_nav_entry_id_ = 0;
  
  // Debounces network flushes when a user rapidly switches tabs.
  base::OneShotTimer debounce_timer_;
};

#endif  // IOS_CHROME_BROWSER_JATTER_JATTER_FIREBASE_TAB_HELPER_H_