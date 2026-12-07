// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_SERVICE_H_
#define IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_SERVICE_H_

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/containers/circular_deque.h"
#include "base/containers/unique_ptr_adapters.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "components/content_settings/core/browser/content_settings_observer.h"
#include "components/content_settings/core/common/content_settings_pattern.h"
#include "components/favicon_base/favicon_types.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/rag_ingestion/core/auth_wall_classifier.h"
#include "components/rag_ingestion/core/detection_caches.h"
#include "components/rag_ingestion/core/permission_sync.h"
#include "ios/chrome/browser/jatter/rag_ingestion_anon_loader.h"
#include "ios/chrome/browser/jatter/rag_ingestion_network_client.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "url/gurl.h"
#include "url/origin.h"

class ProfileIOS;

class RagIngestionService : public KeyedService,
                            public content_settings::Observer {
 public:
  enum class UserPermission { kUndecided, kGranted, kDenied };
  
  enum class BackendStatus { 
    kKnownAllowed,
    kUnknown,
    kKnownBlocked
  };

  struct BackendPermissionInfo {
    BackendPermissionInfo();
    BackendPermissionInfo(const BackendPermissionInfo&);
    ~BackendPermissionInfo();
    
    BackendStatus status = BackendStatus::kUnknown;
    std::string canonical_host;
    std::string site_name;
    bool can_prompt = false;
    double last_success_at_ms = 0;
    bool is_learning = false;
    bool is_error = false;
    bool requires_upgrade = false;
    // The backend couldn't be reached, and this is its last answer, from up
    // to an hour ago. Good for showing state, not for acting on.
    bool is_stale = false;
  };

  explicit RagIngestionService(ProfileIOS* profile);
  ~RagIngestionService() override;

  void Shutdown() override;

  // --- FLOW A: CONSENT ---

  // The site's permission in this browser's copy: the RAG_INGESTION content
  // setting of its rag_ingestion::CanonicalSiteUrl(). The backend is the
  // source of truth; this is its last answer, or the user's choice here if
  // the backend hasn't confirmed it yet.
  UserPermission GetUserPermission(const GURL& url);
  // The user chose `status` for the site of `url` here: the copy changes now,
  // and the backend is told (see OnContentSettingChanged).
  void SetUserPermission(const GURL& url, UserPermission status);

  // --- FLOW B: CAPABILITY ---

  // Asks the backend about the site of `url`, and makes the copy match its
  // answer. The user's choices here that the backend hasn't confirmed stand
  // instead of its answer, which they're newer than.
  void CheckBackendStatus(
      const GURL& url,
      base::OnceCallback<void(BackendPermissionInfo)> callback);

  // --- FLOW C: INGESTION ---
  // Each upload waits for the backend to allow the site: a copy that says
  // "allowed" may be out of date.
  std::string GetRawPrivateKeyBase64() const; 
  std::string GetPrivateKeyBase64() const;

  // Starts the 4-step pipeline: Chunk -> Embed -> Encrypt -> Ingest
  void StartPassiveLearningPipeline(const GURL& url, 
                                    const std::string& canonical_host,
                                    const std::string& page_title,
                                    const std::string& inner_text);

  void StartDocumentIngestion(const GURL& url,
                              const std::string& page_title,
                              std::string file_bytes,
                              const std::string& mime_type,
                              const std::string& filename);


  // --- DETECTION SUPPORT ---
  // Loads `params.url` with no cookies, at most two at a time per profile,
  // and reports what an anonymous visitor sees. Returns an ID for
  // CancelAnonymousCopy().
  using AnonPageCallback = base::OnceCallback<void(rag_ingestion::AnonPage)>;
  int LoadAnonymousCopy(AnonPageLoader::Params params,
                        AnonPageCallback callback);
  void CancelAnonymousCopy(int request_id);

  // Verdicts of recent checks, shared by the profile's tabs.
  std::optional<rag_ingestion::Verdict> GetCachedVerdict(const GURL& url);
  void CacheVerdict(const GURL& url, rag_ingestion::Verdict verdict);
  void ForgetVerdict(const GURL& url);

  // Records an upload of `text` from `url`. Returns false if the same page
  // was uploaded unchanged lately.
  bool RecordIngestion(const GURL& url, std::string_view text);

  // Tells the backend each change the user makes to the copy.
  void OnContentSettingChanged(const ContentSettingsPattern& primary_pattern,
                               const ContentSettingsPattern& secondary_pattern,
                               ContentSettingsTypeSet content_type_set) override;

  base::WeakPtr<RagIngestionService> GetWeakPtr() { return weak_factory_.GetWeakPtr(); }

 private:
  // `version` is the write queue's version of `site` when the request went
  // out.
  void OnBackendResponse(
      const GURL& site,
      uint64_t version,
      base::OnceCallback<void(BackendPermissionInfo)> client_callback,
      std::optional<base::Value> result);

  // --- Keeping the copy and the backend in step (as on desktop) ---

  void InitializePermissionSync();
  // Settings stored under another address of their site (www., http:) move
  // to the site's own.
  void MoveSettingsToSites();
  // New tokens: maybe a sign-in, maybe another user.
  void OnTokensChanged();
  // Another Jatter user signed in: the copy and the choices waiting for the
  // backend were the last user's.
  void ForgetPermissions();
  // Writes the copy for `site` as the backend has it, without telling it.
  void ApplyBackendPermission(const GURL& site, BackendStatus status);

  // The write queue's sender. An allowed site is sent with its name and icon
  // when they come within the deadline, and without otherwise.
  void SendPermission(const GURL& site,
                      rag_ingestion::SitePermission permission,
                      rag_ingestion::PermissionWriteQueue::SendCallback done);
  void OnMetadataDeadline(const GURL& site, int wait_id);
  void SendPermissionToBackend(
      const GURL& site,
      RagPermissionStatus status,
      const RagSiteMetadata& metadata,
      rag_ingestion::PermissionWriteQueue::SendCallback done);
  // An open tab showing the site, and its title; an empty URL if none.
  std::pair<GURL, std::string> FindOpenPage(const GURL& site);

  // Runs `callback` with whether the backend allows learning the site of
  // `url`. Never from the copy alone.
  void WhenUploadAllowed(const GURL& url,
                         base::OnceCallback<void(bool)> callback);
  void ChunkDocumentIfAllowed(const GURL& url,
                              const std::string& canonical_host,
                              const std::string& page_title,
                              std::string inner_text,
                              bool allowed);
  void IngestDocumentIfAllowed(const GURL& url,
                               const std::string& page_title,
                               std::string file_bytes,
                               const std::string& mime_type,
                               const std::string& filename,
                               bool allowed);

  static constexpr size_t kMaxAnonymousCopies = 2;

  struct AnonRequest {
    AnonRequest(int id, AnonPageLoader::Params params,
                AnonPageCallback callback);
    AnonRequest(AnonRequest&&);
    AnonRequest& operator=(AnonRequest&&);
    ~AnonRequest();

    int id;
    AnonPageLoader::Params params;
    AnonPageCallback callback;
  };

  struct RunningAnonCopy {
    RunningAnonCopy();
    RunningAnonCopy(RunningAnonCopy&&);
    RunningAnonCopy& operator=(RunningAnonCopy&&);
    ~RunningAnonCopy();

    std::unique_ptr<AnonPageLoader> loader;
    AnonPageCallback callback;
  };

  struct CachedPermission {
    BackendPermissionInfo info;
    base::TimeTicks fetched;
  };

  void StartQueuedAnonymousCopies();
  void OnAnonymousCopyLoaded(int request_id, rag_ingestion::AnonPage page);

  void FetchRootPageMetadata(const GURL& root_url, 
                             const GURL& original_url,
                             const std::string& active_tab_title);
                             
  void OnRootPageFetched(network::SimpleURLLoader* loader_ptr, 
                         const GURL& original_url, 
                         const std::string& active_tab_title,
                         std::optional<std::string> response_body);

  void FetchFavicon(const GURL& original_url, const GURL& icon_url, RagSiteMetadata metadata);
  
  void OnFaviconFetched(network::SimpleURLLoader* loader_ptr,
                        const GURL& original_url, 
                        const GURL& icon_url,
                        RagSiteMetadata metadata, 
                        std::optional<std::string> response_body);
                        
  void OnNativeFaviconFetched(const GURL& original_url,
                              RagSiteMetadata metadata,
                              const favicon_base::FaviconImageResult& result);

  void FetchManifest(const GURL& original_url, const std::string& manifest_url, const std::string& icon_url, RagSiteMetadata metadata);
  
  void OnManifestFetched(network::SimpleURLLoader* loader_ptr, 
                         const GURL& original_url, 
                         const std::string& icon_url, 
                         RagSiteMetadata metadata, 
                         std::optional<std::string> response_body);

  // The end of the metadata fetches for an allowed site: sends it, unless the
  // deadline already did.
  void FinalizePermissionGrant(const GURL& url, RagPermissionStatus status, const RagSiteMetadata& metadata);

  std::string ExtractMetaTag(const std::string& html, const std::string& key);
  std::string ExtractIconUrl(const std::string& html, const GURL& root_url);
  std::string ExtractBestSiteName(const std::string& html, const GURL& root_url);
  std::string ExtractManifestUrl(const std::string& html, const GURL& root_url);

  void OnDocumentChunked(const GURL& url, std::optional<base::Value> result);
  void OnChunksEmbedded(const GURL& url, 
                        std::vector<std::string> chunks, 
                        std::optional<base::Value> result);
  
  std::vector<std::string> EncryptChunks(const std::vector<std::string>& chunks);
  std::string FilterMhtmlToTextOnly(const std::string& mhtml_data);
  void OnDocumentParsed(const GURL& url, std::optional<base::Value> result);
  std::string EncryptSingleString(const std::string& clear_text);

  base::CancelableTaskTracker favicon_task_tracker_;
  raw_ptr<ProfileIOS> profile_;
  
  std::set<std::unique_ptr<network::SimpleURLLoader>, base::UniquePtrComparator> metadata_loaders_;
  std::unique_ptr<RagIngestionNetworkClient> network_client_;
  
  // The user's choices on their way to the backend.
  std::unique_ptr<rag_ingestion::PermissionWriteQueue> write_queue_;
  base::CallbackListSubscription tokens_subscription_;

  // An allowed site's send, waiting for its name and icon.
  struct MetadataWait {
    MetadataWait();
    MetadataWait(MetadataWait&&);
    MetadataWait& operator=(MetadataWait&&);
    ~MetadataWait();
    int id = 0;
    rag_ingestion::PermissionWriteQueue::SendCallback done;
  };
  std::map<GURL, MetadataWait> metadata_waits_;
  int last_metadata_wait_id_ = 0;

  // Set while this class writes the copy itself (the backend's answer, a
  // setting moved to its site, another user's forgotten), so that the write
  // isn't taken for the user's choice and sent back to the backend.
  bool updating_copy_ = false;

  std::map<int, RunningAnonCopy> running_anon_copies_;
  base::circular_deque<AnonRequest> anon_queue_;
  int next_anon_request_id_ = 1;

  // By rag_ingestion::CanonicalSiteUrl().
  std::map<GURL, CachedPermission> permission_cache_;
  rag_ingestion::VerdictCache verdict_cache_;
  rag_ingestion::RecentIngestions recent_ingestions_;

  base::WeakPtrFactory<RagIngestionService> weak_factory_{this};
};

#endif  // IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_SERVICE_H_