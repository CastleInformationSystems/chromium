#ifndef JATTER_FIREBASE_CLIENT_H_
#define JATTER_FIREBASE_CLIENT_H_

#include <map>
#include <set>
#include <string>
#include <vector>

#include "base/containers/unique_ptr_adapters.h"
#include "base/functional/callback.h"
#include "base/memory/singleton.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/supports_user_data.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile.h"
#include "components/history/core/browser/history_service_observer.h"
#include "components/history/core/browser/history_types.h"
#include "components/keyed_service/core/keyed_service.h"
#include "content/public/browser/render_frame_host.h"
#include "services/network/public/cpp/simple_url_loader.h"

namespace user_prefs {
class PrefRegistrySyncable;
}

class JatterFirebaseClient : public history::HistoryServiceObserver,
                             public KeyedService {
 public:
  using ResponseCallback = base::OnceCallback<void(std::optional<std::string>)>;
  using CreateUrlLoaderCallback =
      std::function<std::unique_ptr<network::SimpleURLLoader>()>;

  explicit JatterFirebaseClient(Profile* profile);
  ~JatterFirebaseClient() override;

  // KeyedService:
  // Stops observing history before the HistoryService shuts down, which 159
  // DCHECKs (the factory DependsOn HistoryServiceFactory, so this runs first).
  void Shutdown() override;

  static void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry);

  void OnURLVisitedWithNavigationId(
      history::HistoryService* history_service,
      const history::VisitedURLInfo& visited_url_info) override;
  void OnHistoryDeletions(history::HistoryService* history_service,
                     const history::DeletionInfo& deletion_info) override;
  void HistoryServiceBeingDeleted(
      history::HistoryService* history_service) override;

  // Step 4 FRE history ingestion
  void LogBulkWebPageVisits(Profile* profile, base::ListValue visits_list);

  static void SetAuthorizationnHeader(
      Profile* profile,
      network::ResourceRequest* resource_request);

  void Invoke(Profile* profile,
              CreateUrlLoaderCallback url_loader_creator,
              ResponseCallback callback,
              bool allow_anonymous = false);
  void SetAuthReady(); 

  // Signs this profile in as the user of `custom_token`, which the web app
  // hands the browser (window.sendAuthToken), and stores that user's tokens.
  // The exchange belongs to the profile rather than the page that sent the
  // token, so it completes after that page is gone: the first run's page
  // closes as soon as it ends. Only the latest exchange's tokens are kept, so
  // one that answers late can't put back an earlier user.
  void SignInWithCustomToken(const std::string& custom_token);

  // Called by JatterTabHelper with a page's foreground time and its latest
  // title (empty when the page set none). Sends the visit history reported for
  // that navigation; a final flush then forgets it.
  void UpdateActiveDuration(int64_t nav_entry_id,
                            double duration_micros,
                            const std::string& title,
                            bool is_final_flush);

 private:
  // A visit as history reported it, kept until its tab flushes. Its payload is
  // built at send time, with the page's latest title and the key present then.
  struct PendingVisit {
    PendingVisit();
    PendingVisit(PendingVisit&&);
    PendingVisit& operator=(PendingVisit&&);
    ~PendingVisit();

    int64_t visit_id = 0;
    std::string url;
    std::string title;
    int visit_count = 0;
    int typed_count = 0;
    double last_visit_time_micros = 0;
    double visit_time_micros = 0;
    int64_t from_visit = 0;
    std::string external_referrer_url;
  };

  // A flush that arrived before history reported its visit.
  struct ParkedFlush {
    double duration_micros = 0;
    std::string title;
  };

  void OnResponseReceivedWithRetry(
        network::SimpleURLLoader* loader,
        base::WeakPtr<Profile> weak_profile,
        JatterFirebaseClient::CreateUrlLoaderCallback url_loader_creator,
        JatterFirebaseClient::ResponseCallback callback,
        bool allow_anonymous,
        std::optional<std::string> response_body);

  void OnResponseReceived(network::SimpleURLLoader* loader,
                          ResponseCallback callback,
                          std::optional<std::string> response_body);

  void OnAuthenticationResponseReceived(
      network::SimpleURLLoader* loader,
      base::WeakPtr<Profile> weak_profile,
      CreateUrlLoaderCallback url_loader_creator,
      ResponseCallback callback,
      std::optional<std::string> response_body);   

  void RefreshAuthToken(Profile* profile,
                        CreateUrlLoaderCallback url_loader_creator,
                        ResponseCallback callback);

  // Ends a refresh, ready or not, and sends the requests that waited for it.
  void FinishRefresh();

  void OnCustomTokenResponse(network::SimpleURLLoader* loader,
                             uint64_t sequence,
                             std::optional<std::string> response_body);

  void RemoveUrlLoader(network::SimpleURLLoader* loader);

  void ExecuteNetworkRequest(Profile* profile, std::string json_body);
  void ExecuteDeleteRequest(Profile* profile, std::string json_body);

  bool is_auth_ready_ = false;
  bool is_refreshing_ = false;
  // Counts SignInWithCustomToken's exchanges; the latest is the one kept.
  uint64_t custom_token_sequence_ = 0;
  std::vector<base::OnceClosure> pending_network_tasks_;
  std::map<int64_t, PendingVisit> pending_visits_;
  std::map<int64_t, ParkedFlush> pending_durations_;
  std::vector<base::OnceClosure> pending_retries_;
  base::ScopedObservation<history::HistoryService, history::HistoryServiceObserver>
      history_observation_{this};
  std::set<std::unique_ptr<network::SimpleURLLoader>, base::UniquePtrComparator>
      loaders_;
  base::CancelableTaskTracker task_tracker_;
  raw_ptr<Profile> profile_;

  base::WeakPtrFactory<JatterFirebaseClient> weak_ptr_factory_{this};
};

#endif  // JATTER_FIREBASE_CLIENT_H_
