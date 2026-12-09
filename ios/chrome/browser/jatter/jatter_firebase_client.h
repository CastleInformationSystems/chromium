// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef IOS_CHROME_BROWSER_JATTER_JATTER_FIREBASE_CLIENT_H_
#define IOS_CHROME_BROWSER_JATTER_JATTER_FIREBASE_CLIENT_H_

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/containers/unique_ptr_adapters.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_multi_source_observation.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/values.h"
#include "components/history/core/browser/history_service_observer.h"
#include "components/history/core/browser/history_types.h"
#include "components/keyed_service/core/keyed_service.h"
#include "services/network/public/cpp/simple_url_loader.h"

namespace history { class QueryResults; }

class ProfileIOS;

// Inherit publicly from KeyedService alongside the History observer
class JatterFirebaseClient : public KeyedService,
                             public history::HistoryServiceObserver {
 public:
  // 1. Moved to public so std::make_unique inside the Factory can access them
  JatterFirebaseClient();
  ~JatterFirebaseClient() override;

  // KeyedService:
  // Stops observing history before the HistoryService shuts down (the factory
  // DependsOn ios::HistoryServiceFactory, so this runs first).
  void Shutdown() override;

  JatterFirebaseClient(const JatterFirebaseClient&) = delete;
  JatterFirebaseClient& operator=(const JatterFirebaseClient&) = delete;

  using ResponseCallback = base::OnceCallback<void(std::optional<std::string>)>;
  using CreateUrlLoaderCallback =
      std::function<std::unique_ptr<network::SimpleURLLoader>()>;

  void StartObservingProfile(ProfileIOS* profile);
  void SetAuthReady();

  // Signs `profile` in as the user of `custom_token`, which the web app hands
  // the browser (window.sendAuthToken), and stores that user's tokens. The
  // exchange belongs to the profile rather than the page that sent the token,
  // so it completes after that page is gone: the first run's web view closes
  // as soon as it ends. Only the latest exchange's tokens are kept, so one
  // that answers late can't put back an earlier user.
  void SignInWithCustomToken(ProfileIOS* profile,
                             const std::string& custom_token);
  void UpdateActiveDuration(ProfileIOS* profile, int64_t nav_entry_id, double duration_micros, bool is_final_flush);

  // history::HistoryServiceObserver overrides:
  void OnURLVisitedWithNavigationId(
      history::HistoryService* history_service,
      const history::VisitedURLInfo& visited_url_info) override;
  void OnHistoryDeletions(history::HistoryService* history_service,
                          const history::DeletionInfo& deletion_info) override;
  void HistoryServiceBeingDeleted(
      history::HistoryService* history_service) override;
  void LogBulkWebPageVisits(ProfileIOS* profile, base::ListValue visits_list);
  void UploadImportedHistory(ProfileIOS* profile);

  static void SetAuthorizationHeader(
      ProfileIOS* profile,
      network::ResourceRequest* resource_request);

  void Invoke(ProfileIOS* profile,
              CreateUrlLoaderCallback url_loader_creator,
              ResponseCallback callback,
              bool allow_anonymous = false);

 private:
  void ExecuteNetworkRequest(ProfileIOS* profile, std::string json_body);
  void ExecuteDeleteRequest(ProfileIOS* profile, std::string json_body);

  void OnResponseReceivedWithRetry(network::SimpleURLLoader* loader,
                                   base::WeakPtr<ProfileIOS> profile,
                                   CreateUrlLoaderCallback url_loader_creator,
                                   ResponseCallback callback,
                                   bool allow_anonymous,
                                   std::optional<std::string> response_body);

  void OnResponseReceived(network::SimpleURLLoader* loader,
                          ResponseCallback callback,
                          std::optional<std::string> response_body);

  void OnAuthenticationResponseReceived(
      network::SimpleURLLoader* loader,
      base::WeakPtr<ProfileIOS> profile,
      CreateUrlLoaderCallback url_loader_creator,
      ResponseCallback callback,
      std::optional<std::string> response_body);

  void RefreshAuthToken(ProfileIOS* profile,
                        CreateUrlLoaderCallback url_loader_creator,
                        ResponseCallback callback);

  // Ends a refresh, ready or not, and sends the requests that waited for it.
  void FinishRefresh();

  void OnCustomTokenResponse(network::SimpleURLLoader* loader,
                             base::WeakPtr<ProfileIOS> profile,
                             uint64_t sequence,
                             std::optional<std::string> response_body);

  void RemoveUrlLoader(network::SimpleURLLoader* loader);

  void OnHistoryQueriedForBulkUpload(base::WeakPtr<ProfileIOS> weak_profile,
                                     history::QueryResults results);

  bool is_auth_ready_ = false;
  bool is_refreshing_ = false;
  // Counts SignInWithCustomToken's exchanges; the latest is the one kept.
  uint64_t custom_token_sequence_ = 0;
  
  std::vector<base::OnceClosure> pending_network_tasks_;
  std::vector<base::OnceClosure> pending_retries_;
  
  std::map<int64_t, base::DictValue> pending_visits_;
  std::map<int64_t, double> pending_durations_;

  base::flat_map<history::HistoryService*, ProfileIOS*> observed_profiles_;
  base::ScopedMultiSourceObservation<history::HistoryService, history::HistoryServiceObserver> history_observations_{this};

  std::set<std::unique_ptr<network::SimpleURLLoader>, base::UniquePtrComparator> loaders_;
  
  base::CancelableTaskTracker task_tracker_;
  base::WeakPtrFactory<JatterFirebaseClient> weak_ptr_factory_{this};
};

#endif  // IOS_CHROME_BROWSER_JATTER_JATTER_FIREBASE_CLIENT_H_