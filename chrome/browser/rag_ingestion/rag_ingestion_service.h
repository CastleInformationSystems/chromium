// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_RAG_INGESTION_RAG_INGESTION_SERVICE_H_
#define CHROME_BROWSER_RAG_INGESTION_RAG_INGESTION_SERVICE_H_

#include <array>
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
#include "base/scoped_observation.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/rag_ingestion/rag_ingestion_network_client.h"
#include "components/content_settings/core/browser/content_settings_observer.h"
#include "components/content_settings/core/common/content_settings_pattern.h"
#include "components/favicon_base/favicon_types.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/rag_ingestion/core/auth_wall_classifier.h"
#include "components/rag_ingestion/core/detection_caches.h"
#include "components/rag_ingestion/core/permission_sync.h"
#include "content/public/browser/download_manager.h"
#include "crypto/aead.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "url/gurl.h"
#include "url/origin.h"

class AnonPageLoader;
class Profile;

class RagIngestionService : public KeyedService,
                            public content::DownloadManager::Observer,
                            public download::DownloadItem::Observer,
                            public content_settings::Observer {
 public:
  // [RENAME] "PermissionStatus" was too vague. Let's be specific.
  enum class UserPermission { kUndecided, kGranted, kDenied };
  
  // Update the Enum to be more descriptive for the internal flow
  enum class BackendStatus { 
    kKnownAllowed,   // Server has record: "User allowed this before"
    kUnknown,        // Server has no record: "New site"
    kKnownBlocked    // Server has record: "User blocked this"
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
    // The backend couldn't be reached, and this is the last answer it gave.
    // Good for showing state; not for uploading.
    bool is_stale = false;
  };

  explicit RagIngestionService(Profile* profile);
  ~RagIngestionService() override;

  // KeyedService implementation.
  void Shutdown() override;

  // --- FLOW A: CONSENT (User & Disk) ---

  // The site's permission in this browser's copy: the RAG_INGESTION content
  // setting of its rag_ingestion::CanonicalSiteUrl(). The backend is the
  // source of truth; this is its last answer, or the user's choice here if
  // the backend hasn't confirmed it yet. Fast and synchronous.
  UserPermission GetUserPermission(const GURL& url);

  // The user chose `status` for the site of `url` here: the copy changes
  // now, and the backend is told (see OnContentSettingChanged).
  void SetUserPermission(const GURL& url, UserPermission status);

  // --- FLOW B: CAPABILITY (Network) ---

  // Asks the backend about the site of `url`, and makes the copy match its
  // answer. The user's choices here that the backend hasn't confirmed stand
  // instead of its answer, which they're newer than. Definite answers are
  // reused for a short while per site (see detection_caches.h), and the last
  // one stands in, marked is_stale, when the backend can't be reached.
  void CheckBackendStatus(
      const GURL& url,
      base::OnceCallback<void(BackendPermissionInfo)> callback);

  // --- FLOW C: INGESTION ---
  // Each upload waits for the backend to allow the site: a copy that says
  // "allowed" may be out of date.

  // Starts the 4-step pipeline: Chunk -> Embed -> Encrypt -> Ingest
  void StartPassiveLearningPipeline(const GURL& url, const std::string& inner_text);

  void StartDocumentIngestion(const GURL& url,
                              const std::string& page_title,
                              std::string file_bytes,
                              const std::string& mime_type,
                              const std::string& filename);

  // The entry point for PDF bytes
  void ExtractAndIngestPdf(const GURL& url, const std::vector<uint8_t>& pdf_bytes);

  // Uploads a page's MHTML that FilterMhtmlToTextOnly has already filtered.
  void UploadFilteredPage(const GURL& url,
                          const std::string& page_title,
                          std::string filtered_mhtml);

  // Strips images, CSS, and other non-HTML assets from the MHTML string.
  // Maintains the multipart boundary structure for backend parsing. Static so
  // that it can run on a background thread.
  static std::string FilterMhtmlToTextOnly(const std::string& mhtml_data);

  // --- DETECTION SUPPORT (shared by every tab of this profile) ---

  using AnonPageCallback = base::OnceCallback<void(rag_ingestion::AnonPage)>;

  // Loads `url` in a hidden page without the user's cookies, for comparison
  // with what the user sees. A few load at once, each in an in-memory storage
  // partition that is cleared and reused; the rest wait their turn. Returns an
  // id for CancelAnonymousCopy.
  int LoadAnonymousCopy(const GURL& url, AnonPageCallback callback);
  void CancelAnonymousCopy(int request_id);

  // Verdicts for URLs (fragment ignored) checked recently in any tab.
  std::optional<rag_ingestion::Verdict> GetCachedVerdict(const GURL& url);
  void CacheVerdict(const GURL& url, rag_ingestion::Verdict verdict);
  void ForgetVerdict(const GURL& url);

  // Returns false if this URL, with this text, was uploaded recently, so that
  // revisiting an unchanged page doesn't upload it again. Records it either
  // way.
  bool RecordIngestion(const GURL& url, std::string_view text);

  // Tells the backend each change the user makes to the copy, here or in
  // chrome://settings.
  void OnContentSettingChanged(const ContentSettingsPattern& primary_pattern,
                               const ContentSettingsPattern& secondary_pattern,
                               ContentSettingsTypeSet content_type_set) override;

  base::WeakPtr<RagIngestionService> GetWeakPtr() { return weak_factory_.GetWeakPtr(); }

 private:
  // Network Callback wrapper. `version` is the write queue's version of
  // `site` when the request went out.
  void OnBackendResponse(
      const GURL& site,
      uint64_t version,
      base::OnceCallback<void(BackendPermissionInfo)> client_callback,
      std::optional<base::Value> result);

  // --- Keeping the copy and the backend in step ---

  // Once the profile is up: moves settings to their sites, checks whose they
  // are, and sends the choices that didn't reach the backend before.
  void InitializePermissionSync();
  // Settings stored under another address of their site (www., http:), as
  // they were before sites matched the backend's, move to the site's own.
  void MoveSettingsToSites();
  // New tokens: maybe a sign-in, maybe another user.
  void OnTokensChanged();
  // Another Jatter user signed in: the copy and the choices waiting for the
  // backend were the last user's.
  void ForgetPermissions();
  // Writes the copy for `site` as the backend has it, without telling the
  // backend.
  void ApplyBackendPermission(const GURL& site, BackendStatus status);

  // The write queue's sender. An allowed site is sent with its name and icon
  // when they come within kMetadataDeadline, and without otherwise.
  void SendPermission(const GURL& site,
                      rag_ingestion::SitePermission permission,
                      rag_ingestion::PermissionWriteQueue::SendCallback done);
  void OnMetadataDeadline(const GURL& site, int wait_id);
  void SendPermissionToBackend(
      const GURL& site,
      RagPermissionStatus status,
      const RagSiteMetadata& metadata,
      rag_ingestion::PermissionWriteQueue::SendCallback done);

  // Runs `callback` with whether the backend allows learning the site of
  // `url`: after the user's choice to allow it here reaches the backend, or
  // from the backend's answer. Never from the copy alone.
  void WhenUploadAllowed(const GURL& url,
                         base::OnceCallback<void(bool)> callback);
  void UploadFilteredPageIfAllowed(const GURL& url,
                                   const std::string& page_title,
                                   std::string filtered_mhtml,
                                   bool allowed);
  void IngestDocumentIfAllowed(const GURL& url,
                               const std::string& page_title,
                               std::string file_bytes,
                               const std::string& mime_type,
                               const std::string& filename,
                               bool allowed);
  void ChunkDocumentIfAllowed(const GURL& url,
                              std::string inner_text,
                              bool allowed);

#if !BUILDFLAG(IS_ANDROID)
  // An open tab showing the site, for the name and icon sent with an allowed
  // site; an empty URL if there's none.
  std::pair<GURL, std::string> FindOpenPage(const GURL& site);
  // Shows the user's choice for `site` in its tabs' icons.
  void UpdateTabsForSite(const GURL& site, UserPermission status);
#endif

  // One reusable partition for anonymous copies, and the load using it.
  struct AnonSlot {
    AnonSlot();
    ~AnonSlot();
    std::unique_ptr<AnonPageLoader> loader;
    int request_id = 0;
    AnonPageCallback callback;
    // Cleared between uses; not free until the clearing is done.
    bool clearing = false;
    int clear_generation = 0;
  };

  struct AnonRequest {
    AnonRequest(int id, const GURL& url, AnonPageCallback callback);
    AnonRequest(AnonRequest&&);
    AnonRequest& operator=(AnonRequest&&);
    ~AnonRequest();
    int id;
    GURL url;
    AnonPageCallback callback;
  };

  void StartQueuedAnonymousCopies();
  void OnAnonymousCopyLoaded(size_t slot, rag_ingestion::AnonPage page);
  void ReleaseAnonymousSlot(size_t slot);
  void OnAnonymousSlotCleared(size_t slot, int generation);

  struct CachedPermission {
    BackendPermissionInfo info;
    base::TimeTicks fetched;
  };

  std::string GetRawPrivateKeyBase64() const; 
  std::string GetPrivateKeyBase64() const;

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

  // Manifest Fetching (Priority 1)
  void FetchManifest(const GURL& original_url, const std::string& manifest_url, const std::string& icon_url, RagSiteMetadata metadata);
  void OnManifestFetched(network::SimpleURLLoader* loader_ptr, 
                         const GURL& original_url, 
                         const std::string& icon_url, 
                         RagSiteMetadata metadata, 
                         std::optional<std::string> response_body);

  // The end of the metadata fetches for an allowed site: sends it, unless
  // kMetadataDeadline already did.
  void FinalizePermissionGrant(const GURL& url, RagPermissionStatus status, const RagSiteMetadata& metadata);

  // Parsing Helpers
  std::string ExtractMetaTag(const std::string& html, const std::string& key);
  std::string ExtractIconUrl(const std::string& html, const GURL& root_url);

  // Site Name Priority Extractors (Priorities 2-8)
  std::string ExtractBestSiteName(const std::string& html, const GURL& root_url);
  std::string ExtractManifestUrl(const std::string& html, const GURL& root_url);

  // --- PASSIVE LEARNING PIPELINE CALLBACKS ---
  void OnDocumentChunked(const GURL& url, std::optional<base::Value> result);
  void OnChunksEmbedded(const GURL& url, 
                        std::vector<std::string> chunks, 
                        std::optional<base::Value> result);
  
  // Helper to encrypt the chunks before sending them to ingestDocument
  std::vector<std::string> EncryptChunks(const std::vector<std::string>& chunks);

  void InitializeDownloadObserver();

  // --- DownloadManager::Observer ---
  void OnDownloadCreated(content::DownloadManager* manager,
                         download::DownloadItem* item) override;
  void ManagerGoingDown(content::DownloadManager* manager) override;

  // --- DownloadItem::Observer ---
  void OnDownloadUpdated(download::DownloadItem* item) override;
  void OnDownloadDestroyed(download::DownloadItem* item) override;

  void OnDocumentParsed(const GURL& url, std::optional<base::Value> result);
  std::string EncryptSingleString(const std::string& clear_text);

  base::CancelableTaskTracker favicon_task_tracker_;

  raw_ptr<Profile> profile_;
  
  // Timer 1: Long-running maintenance (e.g., every 4 hours)
  base::RepeatingTimer ingest_trigger_timer_;

  // Timer 2: Short-running poller (e.g., every 5 seconds)
  // Switched to OneShotTimer for recursive scheduling (safer for network).
  base::RepeatingTimer polling_timer_;

  // Loader for metadata/icon fetching (keeps request alive)
  std::set<std::unique_ptr<network::SimpleURLLoader>, base::UniquePtrComparator> metadata_loaders_;
  
  std::unique_ptr<RagIngestionNetworkClient> network_client_;

  // Anonymous copies: two at a time per profile.
  std::array<AnonSlot, 2> anon_slots_;
  base::circular_deque<AnonRequest> anon_queue_;
  int next_anon_request_id_ = 1;

  // By rag_ingestion::CanonicalSiteUrl().
  std::map<GURL, CachedPermission> permission_cache_;
  rag_ingestion::VerdictCache verdict_cache_;
  rag_ingestion::RecentIngestions recent_ingestions_;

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

  // Set by InitializeDownloadObserver(), a task posted at construction. A
  // profile destroyed before it runs has none to remove: asking for the
  // DownloadManager in Shutdown() would create one, and its storage partition,
  // while the profile goes away.
  base::ScopedObservation<content::DownloadManager,
                          content::DownloadManager::Observer>
      download_manager_observation_{this};

  base::WeakPtrFactory<RagIngestionService> weak_factory_{this};
};

#endif  // CHROME_BROWSER_RAG_INGESTION_RAG_INGESTION_SERVICE_H_