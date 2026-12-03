#include "chrome/browser/jatter/jatter_tab_helper.h"

#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/default_tick_clock.h"
#include "chrome/browser/jatter/jatter_firebase_client.h"
#include "chrome/browser/jatter/jatter_firebase_client_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"

JatterTabHelper::JatterTabHelper(content::WebContents* web_contents)
    : content::WebContentsObserver(web_contents),
      content::WebContentsUserData<JatterTabHelper>(*web_contents),
      stopwatch_(base::DefaultTickClock::GetInstance()) {
  stopwatch_.Reset(web_contents->GetVisibility() == content::Visibility::VISIBLE);
}

JatterTabHelper::~JatterTabHelper() = default;

void JatterTabHelper::DidFinishNavigation(content::NavigationHandle* navigation_handle) {
  // 1. Strictly filter for actual cross-document main-frame navigations
  if (!navigation_handle->IsInPrimaryMainFrame() ||
      !navigation_handle->HasCommitted() ||
      navigation_handle->IsSameDocument() ||
      navigation_handle->IsErrorPage() ||
      !navigation_handle->GetURL().SchemeIsHTTPOrHTTPS()) {
    return;
  }

  // 2. Final flush for the document the user is permanently leaving. Its time
  // includes the stretch it's still on screen for, so a page that stayed
  // visible until this navigation is sent too.
  debounce_timer_.Stop();
  FlushToNetwork(/*is_final_flush=*/true);

  // 3. Start timing the new page, running if the tab is actively on screen
  stopwatch_.Reset(web_contents()->GetVisibility() == content::Visibility::VISIBLE);

  // 4. Capture the exact ID that HistoryService will use
  current_nav_entry_id_ = navigation_handle->GetNavigationId();

  // 5. The title usually arrives after commit (TitleWasSet). A page restored
  // from the back/forward cache already has one.
  content::NavigationEntry* entry = navigation_handle->GetNavigationEntry();
  current_entry_unique_id_ = entry ? entry->GetUniqueID() : 0;
  current_title_ = entry ? base::UTF16ToUTF8(entry->GetTitle()) : std::string();
}

void JatterTabHelper::OnVisibilityChanged(content::Visibility visibility) {
  if (visibility == content::Visibility::HIDDEN) {
    // Pause the stopwatch and accumulate the active time
    stopwatch_.Pause();

    // Start the 2-minute debounce timer to prevent network spam during rapid Alt-Tabbing
    debounce_timer_.Start(
        FROM_HERE, base::Minutes(2),
        base::BindOnce(&JatterTabHelper::FlushToNetwork, base::Unretained(this), /*is_final_flush=*/false));

  } else if (visibility == content::Visibility::VISIBLE) {
    // Resume the stopwatch and cancel any pending background flushes
    stopwatch_.Resume();
    debounce_timer_.Stop();
  }
}

void JatterTabHelper::TitleWasSet(content::NavigationEntry* entry) {
  // Only the tracked page's title. A page this helper skips (a non-web page,
  // an error page) keeps the tracked visit's title unchanged.
  if (!entry || current_entry_unique_id_ == 0 ||
      entry->GetUniqueID() != current_entry_unique_id_) {
    return;
  }
  current_title_ = base::UTF16ToUTF8(entry->GetTitle());
}

void JatterTabHelper::WebContentsDestroyed() {
  // The final flush includes the active time up to now
  debounce_timer_.Stop();
  FlushToNetwork(/*is_final_flush=*/true);
}

void JatterTabHelper::FlushToNetwork(bool is_final_flush) {
  if (current_nav_entry_id_ == 0) {
    return;
  }

  // A page that was never on screen isn't sent. Its final flush still reaches
  // the client, so the client can drop the visit it parked.
  const base::TimeDelta duration = stopwatch_.Elapsed();
  if (duration.is_zero() && !is_final_flush) {
    return;
  }

  Profile* profile = Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  if (!profile || profile->IsOffTheRecord()) {
    return; // Audit Check C13: Never upload from Incognito/Guest profiles
  }

  JatterFirebaseClient* client = JatterFirebaseClientFactory::GetForProfile(profile);
  if (client) {
    client->UpdateActiveDuration(current_nav_entry_id_,
                                 duration.InMicroseconds(),
                                 current_title_,
                                 is_final_flush);
  }
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(JatterTabHelper);
