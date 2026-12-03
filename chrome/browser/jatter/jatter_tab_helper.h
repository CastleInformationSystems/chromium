#ifndef CHROME_BROWSER_JATTER_JATTER_TAB_HELPER_H_
#define CHROME_BROWSER_JATTER_JATTER_TAB_HELPER_H_

#include <string>

#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/jatter/jatter_active_stopwatch.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

class JatterTabHelper : public content::WebContentsObserver,
                        public content::WebContentsUserData<JatterTabHelper> {
 public:
  ~JatterTabHelper() override;

  JatterTabHelper(const JatterTabHelper&) = delete;
  JatterTabHelper& operator=(const JatterTabHelper&) = delete;

 private:
  explicit JatterTabHelper(content::WebContents* web_contents);
  friend class content::WebContentsUserData<JatterTabHelper>;

  // content::WebContentsObserver overrides:
  void DidFinishNavigation(content::NavigationHandle* navigation_handle) override;
  void OnVisibilityChanged(content::Visibility visibility) override;
  void TitleWasSet(content::NavigationEntry* entry) override;
  void WebContentsDestroyed() override;

  void FlushToNetwork(bool is_final_flush);

  // Foreground time of the current page, including the stretch still running.
  JatterActiveStopwatch stopwatch_;
  int64_t current_nav_entry_id_ = 0;

  // The current page's navigation entry and its latest title. History has no
  // title yet when it reports a new navigation, so the flush carries this one.
  int current_entry_unique_id_ = 0;
  std::string current_title_;

  // Debounces network flushes when a user rapidly switches tabs.
  base::OneShotTimer debounce_timer_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

#endif  // CHROME_BROWSER_JATTER_JATTER_TAB_HELPER_H_
