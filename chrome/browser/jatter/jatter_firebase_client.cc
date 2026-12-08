#include "chrome/browser/jatter/jatter_firebase_client.h"

#include "base/base64.h"
#include "base/i18n/time_formatting.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/singleton.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "base/uuid.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/jatter/jatter_environment.h"
#include "chrome/browser/jatter/jatter_token_storage.h"
#include "chrome/browser/jatter/encryption/jatter_encryptor.h"
#include "chrome/browser/profiles/profile.h"
#include "components/history/core/browser/history_service.h"
#include "components/prefs/pref_service.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/storage_partition.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/mojom/url_response_head.mojom.h"

static const net::NetworkTrafficAnnotationTag kFirebaseFunctionAnnotation =
    net::DefineNetworkTrafficAnnotation("firebase_function_call",
                                        R"(
      semantics {
        sender: "Jatter Firebase function caller"
        description: "Invokes Firebase functions through https endpoints"
        trigger: "User navigates to a web page"
        data: "URL the user naviaged to"
        destination: GOOGLE_OWNED_SERVICE
      }
      policy {
        cookies_allowed: NO
        setting: "Not user-configurable"
        policy_exception_justification: "Required for browser history RAG."
      }
    )");

static const net::NetworkTrafficAnnotationTag kFirebaseCustomTokenAnnotation =
    net::DefineNetworkTrafficAnnotation("firebase_custom_token",
                                        R"(
      semantics {
        sender: "Custom Firebase Auth"
        description: "Signs the profile in to Jatter's Firebase project as the user the Jatter web app is signed in as, anonymous or not, using a custom token the web app hands the browser."
        trigger: "The Jatter web app (its first run, or the new tab page) starts or changes its user."
        data: "The Firebase custom token."
        destination: GOOGLE_OWNED_SERVICE
      }
      policy {
        cookies_allowed: NO
        setting: "Not user-configurable"
        policy_exception_justification: "Required for custom token login."
      }
    )");

const char kRagIngestionProfileGuidPref[] = "rag_ingestion.profile_guid";

// static
void JatterFirebaseClient::RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  // Registers the pref with an empty string as the default value
  registry->RegisterStringPref(kRagIngestionProfileGuidPref, "");
}

// Helper to construct the JSON payload per the API spec, fully utilizing HISTORY DB columns
base::DictValue BuildVisitDict(int64_t visit_id,
                                 const std::string& url_string, 
                                 const std::string& title,
                                 int visit_count,
                                 int typed_count,
                                 double last_visit_time_micros,
                                 double visit_time_micros,
                                 int64_t from_visit,
                                 const std::string& external_referrer_url,
                                 double visit_duration_micros,
                                 base::DictValue metadata,
                                 const std::optional<std::string>& private_key) {
  
  base::DictValue url_dict;
  url_dict.Set("url", url_string);
  url_dict.Set("title", title);
  url_dict.Set("visitCount", visit_count);
  url_dict.Set("typedCount", typed_count);
  url_dict.Set("lastVisitTime", last_visit_time_micros);
  url_dict.Set("metadata", metadata.Clone());

  // Attempt to decode the key. Only proceed with encryption if it succeeds.
  std::string decoded_key;
  bool can_encrypt = private_key && base::Base64Decode(*private_key, &decoded_key);

  if (can_encrypt) {
    std::string unencrypted_url_json;
    base::JSONWriter::Write(url_dict, &unencrypted_url_json);
    url_dict.Set("encrypted", JatterEncryptor::Encrypt(unencrypted_url_json, decoded_key));
  }

  base::DictValue visit_dict;
  visit_dict.Set("id", base::NumberToString(visit_id));
  visit_dict.Set("url", std::move(url_dict));
  visit_dict.Set("visitTime", visit_time_micros);
  
  std::string from_visit_str = (from_visit != 0) ? base::NumberToString(from_visit) : "";
  visit_dict.Set("fromVisit", from_visit_str);
  visit_dict.Set("external_referrer_url", external_referrer_url);
  visit_dict.Set("visitDuration", visit_duration_micros);
  
  if (can_encrypt) {
    base::DictValue visit_encrypt_payload;
    visit_encrypt_payload.Set("url", url_string);
    visit_encrypt_payload.Set("external_referrer_url", external_referrer_url);
    
    std::string unencrypted_visit_json;
    base::JSONWriter::Write(visit_encrypt_payload, &unencrypted_visit_json);
    visit_dict.Set("encrypted", JatterEncryptor::Encrypt(unencrypted_visit_json, decoded_key));
  }

  return visit_dict;
}

JatterFirebaseClient::JatterFirebaseClient(Profile* profile) 
    : profile_(profile) {
  
  // Check if auth is already established from a previous session
  JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile_);
  if (!storage->GetIdToken().empty() || !storage->GetRefreshToken().empty()) {
    is_auth_ready_ = true;
  }

  // Automatically start observing history the moment the Profile creates this service
  history::HistoryService* history_service = HistoryServiceFactory::GetForProfile(
      profile_, ServiceAccessType::EXPLICIT_ACCESS);
  if (history_service && !history_observation_.IsObserving()) {
    history_observation_.Observe(history_service);
  }
}

JatterFirebaseClient::~JatterFirebaseClient() = default;

void JatterFirebaseClient::Shutdown() {
  history_observation_.Reset();
}

void JatterFirebaseClient::HistoryServiceBeingDeleted(
    history::HistoryService* history_service) {
  history_observation_.Reset();
}

void JatterFirebaseClient::SetAuthReady() {
  is_auth_ready_ = true;
  
  // Flush all parked requests
  for (auto& task : pending_network_tasks_) {
    std::move(task).Run();
  }
  pending_network_tasks_.clear();
}

void JatterFirebaseClient::SignInWithCustomToken(
    const std::string& custom_token) {
  auto resource_request = std::make_unique<network::ResourceRequest>();
  resource_request->url =
      GURL(std::string("https://identitytoolkit.googleapis.com/v1/"
                       "accounts:signInWithCustomToken?key=") +
           jatter::kFirebaseApiKey);
  resource_request->method = "POST";
  resource_request->credentials_mode = network::mojom::CredentialsMode::kOmit;

  base::DictValue body;
  body.Set("token", custom_token);
  body.Set("returnSecureToken", true);
  std::string json_body;
  base::JSONWriter::Write(body, &json_body);

  auto url_loader = network::SimpleURLLoader::Create(
      std::move(resource_request), kFirebaseCustomTokenAnnotation);
  url_loader->AttachStringForUpload(json_body, "application/json");
  network::SimpleURLLoader* loader_ptr = url_loader.get();
  loaders_.insert(std::move(url_loader));

  auto url_loader_factory = profile_->GetDefaultStoragePartition()
                                ->GetURLLoaderFactoryForBrowserProcess();
  loader_ptr->DownloadToString(
      url_loader_factory.get(),
      base::BindOnce(&JatterFirebaseClient::OnCustomTokenResponse,
                     base::Unretained(this), base::Unretained(loader_ptr),
                     ++custom_token_sequence_),
      1024 * 1024);
}

void JatterFirebaseClient::OnCustomTokenResponse(
    network::SimpleURLLoader* loader,
    uint64_t sequence,
    std::optional<std::string> response_body) {
  const int net_error = loader->NetError();
  RemoveUrlLoader(loader);

  // A newer token arrived while this one was exchanged: its user is current.
  if (sequence != custom_token_sequence_) {
    return;
  }

  const std::string* id_token = nullptr;
  const std::string* refresh_token = nullptr;
  std::optional<base::Value> value;
  if (response_body) {
    value = base::JSONReader::Read(*response_body, base::JSON_PARSE_RFC);
    if (value && value->is_dict()) {
      id_token = value->GetDict().FindString("idToken");
      refresh_token = value->GetDict().FindString("refreshToken");
    }
  }
  if (!id_token || !refresh_token) {
    LOG(WARNING) << "[JatterAuth] Custom token sign-in failed (net error "
                 << net_error << ").";
    return;
  }

  JatterTokenStorage::GetOrCreate(profile_)->SetTokens(*id_token,
                                                       *refresh_token);
  // Sends the requests that waited for a user.
  SetAuthReady();
}

void JatterFirebaseClient::ExecuteNetworkRequest(Profile* profile, std::string json_body) {
  JatterFirebaseClient::Invoke(
      profile,
      [profile, json_body]() {
        GURL endpoint(jatter::kLogWebPageVisitUrl);
        auto request = std::make_unique<network::ResourceRequest>();
        request->url = endpoint;
        request->method = "POST";
        request->headers.SetHeader("Content-Type", "application/json");
        JatterFirebaseClient::SetAuthorizationnHeader(profile, request.get());

        auto loader = network::SimpleURLLoader::Create(std::move(request), kFirebaseFunctionAnnotation);
        loader->SetAllowHttpErrorResults(true);
        loader->AttachStringForUpload(json_body, "application/json");
        return loader;
      },
      // Callback is empty now because RefreshPersonalizedAssistance was removed
      base::BindOnce([](std::optional<std::string> response_body) {}));
}

void JatterFirebaseClient::ExecuteDeleteRequest(Profile* profile, std::string json_body) {
  JatterFirebaseClient::Invoke(
      profile,
      [profile, json_body]() {
        GURL endpoint(std::string(jatter::kBaseApiUrl) + "/deleteBrowsingVisits");
        auto request = std::make_unique<network::ResourceRequest>();
        request->url = endpoint;
        request->method = "POST";
        request->headers.SetHeader("Content-Type", "application/json");
        JatterFirebaseClient::SetAuthorizationnHeader(profile, request.get());

        auto loader = network::SimpleURLLoader::Create(std::move(request), kFirebaseFunctionAnnotation);
        loader->SetAllowHttpErrorResults(true);
        
        // SPEC COMPLIANCE: "On a 500 the browser should retry"
        // This instructs Chromium's network service to automatically backoff and retry 
        // up to 3 times if the server returns a 500 series error.
        loader->SetRetryOptions(3, network::SimpleURLLoader::RETRY_ON_5XX);
        
        loader->AttachStringForUpload(json_body, "application/json");
        return loader;
      },
      base::BindOnce([](std::optional<std::string> response_body) {
        // We don't need to do anything with the response on success.
      }));
}

JatterFirebaseClient::PendingVisit::PendingVisit() = default;
JatterFirebaseClient::PendingVisit::PendingVisit(PendingVisit&&) = default;
JatterFirebaseClient::PendingVisit& JatterFirebaseClient::PendingVisit::operator=(
    PendingVisit&&) = default;
JatterFirebaseClient::PendingVisit::~PendingVisit() = default;

void JatterFirebaseClient::OnURLVisitedWithNavigationId(
    history::HistoryService* history_service,
    const history::VisitedURLInfo& visited_url_info) {
  
  // 1. Extract the navigation ID natively from the struct
  if (!visited_url_info.local_navigation_id.has_value()) {
    return; // We cannot map this visit to a UI tab without the ID
  }
  int64_t nav_entry_id = static_cast<int64_t>(visited_url_info.local_navigation_id.value());

  const history::URLRow& url_row = visited_url_info.url_row;
  const history::VisitRow& visit_row = visited_url_info.visit_row;

  // 2. Ignore subframes & internal pages
  if (!ui::PageTransitionIsMainFrame(visit_row.transition) ||
      base::StartsWith(url_row.url().spec(), jatter::kAppUrl, base::CompareCase::INSENSITIVE_ASCII)) {
    return;
  }

  // Park the raw visit. DO NOT execute a network request yet. The payload is
  // built when the tab flushes, so it carries the page's final title (history
  // has none yet for a new navigation) and the key present then.
  PendingVisit visit;
  visit.visit_id = visit_row.visit_id;
  visit.url = url_row.url().spec();
  visit.title = base::UTF16ToUTF8(url_row.title());
  visit.visit_count = url_row.visit_count();
  visit.typed_count = url_row.typed_count();
  visit.last_visit_time_micros = static_cast<double>((url_row.last_visit() - base::Time::UnixEpoch()).InMicroseconds());
  visit.visit_time_micros = static_cast<double>((visit_row.visit_time - base::Time::UnixEpoch()).InMicroseconds());
  visit.from_visit = visit_row.referring_visit;
  visit.external_referrer_url = visit_row.external_referrer_url.spec();
  pending_visits_[nav_entry_id] = std::move(visit);

  // Race Condition Guard
  auto parked_it = pending_durations_.find(nav_entry_id);
  if (parked_it != pending_durations_.end()) {
    ParkedFlush parked = std::move(parked_it->second);
    pending_durations_.erase(parked_it);

    UpdateActiveDuration(nav_entry_id, parked.duration_micros, parked.title, /*is_final_flush=*/false);
  }
}

void JatterFirebaseClient::UpdateActiveDuration(int64_t nav_entry_id,
                                                double duration_micros,
                                                const std::string& title,
                                                bool is_final_flush) {
  auto visit_it = pending_visits_.find(nav_entry_id);
  if (visit_it == pending_visits_.end()) {
    if (is_final_flush) {
      // The tab closed, but the DB never logged a valid visit for it. Drop the data.
      pending_durations_.erase(nav_entry_id);
    } else {
      pending_durations_[nav_entry_id] = ParkedFlush{duration_micros, title};
    }
    return;
  }

  // A page that was never on screen isn't sent. Its final flush frees it.
  if (duration_micros <= 0) {
    if (is_final_flush) {
      pending_visits_.erase(visit_it);
    }
    return;
  }

  Profile* profile = profile_;
  if (!profile) return;

  // GUID lazy generation
  std::string profile_guid;
  PrefService* prefs = profile->GetPrefs();
  if (prefs) {
    profile_guid = prefs->GetString(kRagIngestionProfileGuidPref);
    if (profile_guid.empty()) {
      profile_guid = base::Uuid::GenerateRandomV4().AsLowercaseString();
      prefs->SetString(kRagIngestionProfileGuidPref, profile_guid);
    }
  }

  // Read the key now, so a visit made before the key arrived is still encrypted
  JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile);
  std::optional<std::string> private_key = storage->GetPrivateKey();
  std::optional<std::string> signature = storage->GetPrivateKeySignature();

  // Verify the key can actually be decoded before attempting encryption
  std::string decoded_key;
  bool can_encrypt = private_key && base::Base64Decode(*private_key, &decoded_key);

  // The tab's title, set after history reported the visit, wins over the
  // history row's, which is empty for a first visit
  const PendingVisit& visit = visit_it->second;
  base::DictValue visit_dict = BuildVisitDict(
      visit.visit_id, visit.url, title.empty() ? visit.title : title,
      visit.visit_count, visit.typed_count, visit.last_visit_time_micros,
      visit.visit_time_micros, visit.from_visit, visit.external_referrer_url,
      duration_micros, base::DictValue(), can_encrypt ? private_key : std::nullopt);

  base::ListValue visits_list;
  visits_list.Append(std::move(visit_dict));

  base::DictValue body;
  body.Set("profileGuid", profile_guid);
  if (can_encrypt && signature) {
    body.Set("keySignature", *signature); // Attach to root
  }
  body.Set("visits", std::move(visits_list));

  std::string json_body;
  base::JSONWriter::Write(body, &json_body);

  base::OnceClosure task = base::BindOnce(
    &JatterFirebaseClient::ExecuteNetworkRequest,
    base::Unretained(this), profile, std::move(json_body));

  if (is_auth_ready_) {
    std::move(task).Run();
  } else {
    pending_network_tasks_.push_back(std::move(task));
  }

  if (is_final_flush) {
    pending_visits_.erase(visit_it);
  }
}

// void JatterFirebaseClient::OnURLVisited(history::HistoryService* history_service,
//                                         const history::VisitedURLInfo& visited_url_info) {
//   const history::URLRow& url_row = visited_url_info.url_row;
//   const history::VisitRow& visit_row = visited_url_info.visit_row;

//   // 1. Ignore subframes
//   if (!ui::PageTransitionIsMainFrame(visit_row.transition)) {
//     return;
//   }

//   // 2. Ignore internal Jatter/NTP pages
//   if (base::StartsWith(url_row.url().spec(), jatter::kAppUrl, 
//                        base::CompareCase::INSENSITIVE_ASCII)) {
//     return;
//   }

//   Profile* profile = profile_;
//   if (!profile) return;
  
//   std::string profile_guid;
//   PrefService* prefs = profile->GetPrefs();
//   if (prefs) {
//     profile_guid = prefs->GetString(kRagIngestionProfileGuidPref);
//     if (profile_guid.empty()) {
//       profile_guid = base::Uuid::GenerateRandomV4().AsLowercaseString();
//       prefs->SetString(kRagIngestionProfileGuidPref, profile_guid);
//     }
//   }

//   JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile);
//   std::optional<std::string> private_key = storage->GetPrivateKey();
//   std::optional<std::string> signature = storage->GetPrivateKeySignature();

//   // 1. Verify the key can actually be decoded before attempting encryption
//   std::string decoded_key;
//   bool can_encrypt = private_key && base::Base64Decode(*private_key, &decoded_key);

//   double visit_time_micros = static_cast<double>((visit_row.visit_time - base::Time::UnixEpoch()).InMicroseconds());
//   double last_visit_time_micros = static_cast<double>((url_row.last_visit() - base::Time::UnixEpoch()).InMicroseconds());
//   double visit_duration_micros = static_cast<double>(visit_row.visit_duration.InMicroseconds());

//   base::ListValue visits_list;
//   visits_list.Append(BuildVisitDict(
//       visit_row.visit_id, 
//       url_row.url().spec(), 
//       base::UTF16ToUTF8(url_row.title()), 
//       url_row.visit_count(), 
//       url_row.typed_count(), 
//       last_visit_time_micros, 
//       visit_time_micros, 
//       visit_row.referring_visit, 
//       visit_row.external_referrer_url.spec(),    
//       visit_duration_micros,                     
//       base::DictValue(),
//       can_encrypt ? private_key : std::nullopt
//   ));

//   base::DictValue body;
//   body.Set("profileGuid", profile_guid);
  
//   // 3. ONLY attach the signature if encryption was actually successful
//   if (can_encrypt && signature) {
//     body.Set("keySignature", *signature);
//   }
  
//   body.Set("visits", std::move(visits_list));

//   // Serialize JSON *before* the lambda to keep the lambda entirely copyable
//   std::string json_body;
//   base::JSONWriter::Write(body, &json_body);

//   ExecuteNetworkRequest(profile, std::move(json_body));
// }

void JatterFirebaseClient::OnHistoryDeletions(history::HistoryService* history_service,
                                         const history::DeletionInfo& deletion_info) {
  // Edge Case #1: Ignore routine 90-day background garbage collection.
  // We only sync explicit manual user deletions to the backend.
  if (deletion_info.is_from_expiration()) {
    return;
  }

  Profile* profile = profile_;
  if (!profile) return;

  std::string profile_guid;
  PrefService* prefs = profile->GetPrefs();
  if (prefs) {
    profile_guid = prefs->GetString(kRagIngestionProfileGuidPref);
    if (profile_guid.empty()) return; // Nothing to delete on backend if no GUID exists
  }

  // Edge Case #2 & The Half-Open Interval: Process the Time Range (if any)
  std::optional<base::DictValue> range_dict;
  
  if (deletion_info.IsAllHistory()) {
    // Clamp "All Time" so we don't overflow the backend JSON/JS parsers
    range_dict = base::DictValue();
    range_dict->Set("beginTime", 0.0);
    double now_micros = static_cast<double>((base::Time::Now() - base::Time::UnixEpoch()).InMicroseconds());
    range_dict->Set("endTime", now_micros);
  } else if (deletion_info.time_range().IsValid()) {
    range_dict = base::DictValue();
    double begin_micros = static_cast<double>((deletion_info.time_range().begin() - base::Time::UnixEpoch()).InMicroseconds());
    double end_micros = static_cast<double>((deletion_info.time_range().end() - base::Time::UnixEpoch()).InMicroseconds());
    
    range_dict->Set("beginTime", begin_micros);
    range_dict->Set("endTime", end_micros);
  }

  // Edge Case #3: Process the Visit IDs (Gracefully handles empty lists)
  std::vector<std::string> all_visit_ids;
  for (const auto& visit_id : deletion_info.deleted_visit_ids()) {
    if (visit_id != 0) {
      all_visit_ids.push_back(base::NumberToString(visit_id));
    }
  }

  // If there's literally nothing to tell the backend, abort
  if (!range_dict && all_visit_ids.empty()) {
    return;
  }

  // Chunking (Max 5,000 per call per spec)
  const size_t kMaxBatchSize = 5000;
  size_t i = 0;
  bool is_first_chunk = true;

  do {
    base::DictValue body;
    body.Set("profileGuid", profile_guid);

    // Only attach the time range to the *first* chunk to prevent the backend 
    // from running the heavy time-range deletion query multiple times.
    if (is_first_chunk && range_dict) {
      body.Set("range", range_dict->Clone());
    }

    base::ListValue chunk_ids;
    size_t chunk_end = std::min(i + kMaxBatchSize, all_visit_ids.size());
    for (; i < chunk_end; ++i) {
      chunk_ids.Append(all_visit_ids[i]);
    }

    if (!chunk_ids.empty()) {
      body.Set("visitIds", std::move(chunk_ids));
    }

    std::string json_body;
    base::JSONWriter::Write(body, &json_body);

    base::OnceClosure task = base::BindOnce(
        &JatterFirebaseClient::ExecuteDeleteRequest,
        base::Unretained(this), profile, std::move(json_body));

    if (is_auth_ready_) std::move(task).Run();
    else pending_network_tasks_.push_back(std::move(task));

    is_first_chunk = false;

  } while (i < all_visit_ids.size());
}

void JatterFirebaseClient::LogBulkWebPageVisits(Profile* profile, base::ListValue visits_list) {
  if (visits_list.empty()) return;

  std::string profile_guid;
  PrefService* prefs = profile->GetPrefs();
  if (prefs) {
    profile_guid = prefs->GetString(kRagIngestionProfileGuidPref);
    if (profile_guid.empty()) {
      profile_guid = base::Uuid::GenerateRandomV4().AsLowercaseString();
      prefs->SetString(kRagIngestionProfileGuidPref, profile_guid);
    }
  }

  JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile);
  std::optional<std::string> signature = storage->GetPrivateKeySignature();
  std::optional<std::string> private_key = storage->GetPrivateKey();

  // 1. Verify key validity upfront
  std::string decoded_key;
  bool can_encrypt = private_key && base::Base64Decode(*private_key, &decoded_key);

  const size_t kMaxBatchSize = 2000;
  base::ListValue current_batch;
  
  for (auto& visit_val : visits_list) {
    if (!visit_val.is_dict()) continue;
    
    // Grab the mutable dictionary reference
    base::DictValue& visit_dict = visit_val.GetDict();
    
    // 2. Only attempt encryption if the key is valid
    if (can_encrypt) {
      base::DictValue* url_dict = visit_dict.FindDict("url");
      if (url_dict) {
        std::string unencrypted_url_json;
        base::JSONWriter::Write(*url_dict, &unencrypted_url_json);
        url_dict->Set("encrypted", JatterEncryptor::Encrypt(unencrypted_url_json, decoded_key));
      }

      base::DictValue visit_encrypt_payload;
      if (url_dict) {
        if (const std::string* visit_url = url_dict->FindString("url")) {
          visit_encrypt_payload.Set("url", *visit_url);
        }
      }
      if (const std::string* ext_ref = visit_dict.FindString("external_referrer_url")) {
        visit_encrypt_payload.Set("external_referrer_url", *ext_ref);
      }
      
      std::string unencrypted_visit_json;
      base::JSONWriter::Write(visit_encrypt_payload, &unencrypted_visit_json);
      visit_dict.Set("encrypted", JatterEncryptor::Encrypt(unencrypted_visit_json, decoded_key));
    }

    current_batch.Append(std::move(visit_val));
    
    if (current_batch.size() >= kMaxBatchSize) {
      base::DictValue body;
      body.Set("profileGuid", profile_guid);
      
      // 3. Only attach the signature if encryption was executed
      if (can_encrypt && signature) {
        body.Set("keySignature", *signature);
      }
      body.Set("visits", std::move(current_batch));

      std::string json_body;
      base::JSONWriter::Write(body, &json_body);

      base::OnceClosure task = base::BindOnce(
          &JatterFirebaseClient::ExecuteNetworkRequest,
          base::Unretained(this), profile, std::move(json_body));

      if (is_auth_ready_) std::move(task).Run();
      else pending_network_tasks_.push_back(std::move(task));

      current_batch = base::ListValue();
    }
  }

  // Flush remaining visits
  if (!current_batch.empty()) {
    base::DictValue body;
    body.Set("profileGuid", profile_guid);
    
    // 4. Protect the final batch flush
    if (can_encrypt && signature) {
      body.Set("keySignature", *signature);
    }
    body.Set("visits", std::move(current_batch));

    std::string json_body;
    base::JSONWriter::Write(body, &json_body);

    base::OnceClosure task = base::BindOnce(
        &JatterFirebaseClient::ExecuteNetworkRequest,
        base::Unretained(this), profile, std::move(json_body));

    if (is_auth_ready_) std::move(task).Run();
    else pending_network_tasks_.push_back(std::move(task));
  }
}

void JatterFirebaseClient::SetAuthorizationnHeader(
    Profile* profile,
    network::ResourceRequest* resource_request) {
  JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile);
  std::string id_token = storage->GetIdToken();
  // Fix C5: Only set the header if the token actually exists
  if (!id_token.empty()) {
    resource_request->headers.SetHeader("Authorization", "Bearer " + id_token);
  } else {
#ifndef JATTER_PRODUCTION_MODE
    DVLOG(1) << "[JatterFirebaseClient] Sending request anonymously (no ID token present).";
#endif
  }
}

void JatterFirebaseClient::Invoke(
    Profile* profile,
    JatterFirebaseClient::CreateUrlLoaderCallback url_loader_creator,
    JatterFirebaseClient::ResponseCallback callback,
    bool allow_anonymous) {
  
  // Guard: Abort immediately if the profile has no auth token
  JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile);
  if (storage->GetIdToken().empty()) {
    // If we lack an ID token but have a refresh token, try to reinit the session
    if (!storage->GetRefreshToken().empty()) {
      RefreshAuthToken(profile, url_loader_creator, std::move(callback));
      return;
    }
    
    // Fix C5: If BOTH are empty, abort ONLY IF anonymous sending is not allowed
    if (!allow_anonymous) {
      std::move(callback).Run(std::nullopt);
      return;
    }
    // If allow_anonymous is true, it safely falls through the end of this block 
    // and continues to send the network request!
  }

  std::unique_ptr<network::SimpleURLLoader> url_loader(url_loader_creator());
  network::SimpleURLLoader* loader_ptr = url_loader.get();

  auto url_loader_factory = profile->GetDefaultStoragePartition()
                                ->GetURLLoaderFactoryForBrowserProcess();

  loaders_.insert(std::move(url_loader));

  loader_ptr->DownloadToString(
      url_loader_factory.get(),
      base::BindOnce(&JatterFirebaseClient::OnResponseReceivedWithRetry,
                     base::Unretained(this), base::Unretained(loader_ptr),
                     profile->GetWeakPtr(), url_loader_creator,
                     std::move(callback),
                     allow_anonymous),
      network::SimpleURLLoader::kMaxBoundedStringDownloadSize);
}

void JatterFirebaseClient::RefreshAuthToken(
    Profile* profile,
    JatterFirebaseClient::CreateUrlLoaderCallback url_loader_creator,
    JatterFirebaseClient::ResponseCallback callback) {
  JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile);
  std::string refresh_token = storage->GetRefreshToken();

  // Guard: Abort immediately if there is no refresh token
  if (refresh_token.empty()) {
    LOG(ERROR) << "No refresh token available to refresh auth.";
    std::move(callback).Run(std::nullopt);
    // Never leave the refresh marked as running: every later auth failure
    // would wait for it forever.
    FinishRefresh();
    return;
  }

  GURL url(std::string("https://securetoken.googleapis.com/v1/token?key=") +
           jatter::kFirebaseApiKey);

  auto resource_request = std::make_unique<network::ResourceRequest>();
  resource_request->url = url;
  resource_request->method = "POST";
  resource_request->headers.SetHeader("Content-Type",
                                      "application/x-www-form-urlencoded");

  std::string body = "grant_type=refresh_token&refresh_token=" + refresh_token;

  auto url_loader = network::SimpleURLLoader::Create(
      std::move(resource_request), kFirebaseFunctionAnnotation);
  network::SimpleURLLoader* loader_ptr = url_loader.get();

  loaders_.insert(std::move(url_loader));
  loader_ptr->AttachStringForUpload(body, "application/x-www-form-urlencoded");

  auto url_loader_factory = profile->GetDefaultStoragePartition()
                                ->GetURLLoaderFactoryForBrowserProcess();

  loader_ptr->DownloadToString(
      url_loader_factory.get(),
      base::BindOnce(&JatterFirebaseClient::OnAuthenticationResponseReceived,
                     base::Unretained(this), base::Unretained(loader_ptr),
                     profile->GetWeakPtr(), url_loader_creator,
                     std::move(callback)),
      1024 * 1024);
}

void JatterFirebaseClient::OnResponseReceivedWithRetry(
        network::SimpleURLLoader* loader,
        base::WeakPtr<Profile> weak_profile,
        JatterFirebaseClient::CreateUrlLoaderCallback url_loader_creator,
        JatterFirebaseClient::ResponseCallback callback,
        bool allow_anonymous,
        std::optional<std::string> response_body) {
  // Guard: Safely exit if the profile was destroyed
  if (!weak_profile) {
    RemoveUrlLoader(loader);
    return;
  }
  Profile* profile = weak_profile.get();

  bool did_attempt_refresh = false;

  // 1. Grab the actual HTTP Status Code from the network layer
  int response_code = 0;
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    response_code = loader->ResponseInfo()->headers->response_code();
  }

  // 2. Determine if we need to refresh the token
  bool needs_refresh = false;

  // Trigger on known auth errors, OR 500 errors (since the backend crashes on expired tokens)
  if (response_code == 401 || response_code == 403 || response_code == 500) {
      needs_refresh = true;
  }

  // 3. Fallback: Keep the JSON check just in case the server ever returns a 200 OK 
  // with a JSON payload of {"status": "UNAUTHENTICATED"}
  if (!needs_refresh && response_body) {
    std::optional<base::Value> value = 
        base::JSONReader::Read(*response_body, base::JSON_PARSE_CHROMIUM_EXTENSIONS);

    if (value && value->is_dict()) {
      const std::string* status = value->GetDict().FindString("status");
      // Safely check if pointer is valid before dereferencing
      if (status && *status == "UNAUTHENTICATED") {
        needs_refresh = true;
      }
    }
  }

  // Without a refresh token (a profile the web app hasn't signed in yet,
  // sending anonymously) there's nothing to refresh: the caller gets the
  // response as it is, as for any other failure.
  if (JatterTokenStorage::GetOrCreate(profile)->GetRefreshToken().empty()) {
    needs_refresh = false;
  }

  // 4. Execute the Refresh
  if (needs_refresh) {
    LOG(INFO) << "[RAG] Auth failure detected (HTTP " << response_code 
              << "). Attempting token refresh...";
    
    did_attempt_refresh = true;
    
    if (!is_refreshing_) {
      is_refreshing_ = true;
      RefreshAuthToken(profile, url_loader_creator, std::move(callback));
    } else {
      // Queue this request to execute once the in-flight refresh completes
      pending_retries_.push_back(base::BindOnce(
          &JatterFirebaseClient::Invoke, 
          weak_ptr_factory_.GetWeakPtr(),
          profile, 
          std::move(url_loader_creator), 
          std::move(callback),
          allow_anonymous));
    }
  }

  // 5. If no refresh was needed, pass the data back to the caller normally
  if (!did_attempt_refresh) {
    std::optional<std::string> result;
    if (response_body) {
      result = std::move(*response_body);
    }
    std::move(callback).Run(result);
  }

  RemoveUrlLoader(loader);
}

void JatterFirebaseClient::OnResponseReceived(
    network::SimpleURLLoader* loader,
    JatterFirebaseClient::ResponseCallback callback,
    std::optional<std::string> response_body) {
  std::optional<std::string> result;
  if (response_body) {
    result = std::move(*response_body);
  }
  std::move(callback).Run(result);
  RemoveUrlLoader(loader);
}

void JatterFirebaseClient::OnAuthenticationResponseReceived(
    network::SimpleURLLoader* loader,
    base::WeakPtr<Profile> weak_profile,
    JatterFirebaseClient::CreateUrlLoaderCallback url_loader_creator,
    JatterFirebaseClient::ResponseCallback callback,
    std::optional<std::string> response_body) {
  if (!weak_profile) {
    RemoveUrlLoader(loader);
    return;
  }
  Profile* profile = weak_profile.get();

  bool success = false;

  if (response_body) {
    std::optional<base::Value> value = 
        base::JSONReader::Read(*response_body, base::JSON_PARSE_CHROMIUM_EXTENSIONS);

    if (value && value->is_dict()) {
      const base::DictValue& dict = value->GetDict();
      const std::string* id_token = dict.FindString("id_token");
      const std::string* refresh_token = dict.FindString("refresh_token");
      if (id_token && refresh_token) {
        success = true;

        JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile);
        storage->SetTokens(*id_token, *refresh_token);

        auto url_loader = url_loader_creator();
        network::SimpleURLLoader* loader_ptr = url_loader.get();

        loaders_.insert(std::move(url_loader));
        auto url_loader_factory = profile->GetDefaultStoragePartition()
                                      ->GetURLLoaderFactoryForBrowserProcess();

        loader_ptr->DownloadToString(
            url_loader_factory.get(),
            base::BindOnce(&JatterFirebaseClient::OnResponseReceived,
                           base::Unretained(this), base::Unretained(loader_ptr),
                           std::move(callback)),
            1024 * 1024);
      }
    }
  }

  if (!success) {
    std::move(callback).Run(std::make_optional<std::string>("Error authenticating"));
  }

  RemoveUrlLoader(loader);

  // Release the lock and drain the queue regardless of success/failure
  FinishRefresh();
}

void JatterFirebaseClient::FinishRefresh() {
  is_refreshing_ = false;
  std::vector<base::OnceClosure> retries;
  retries.swap(pending_retries_);
  for (auto& retry_task : retries) {
    std::move(retry_task).Run();
  }
}

void JatterFirebaseClient::RemoveUrlLoader(network::SimpleURLLoader* loader) {
  auto it = std::find_if(
      loaders_.begin(), loaders_.end(),
      [loader](const std::unique_ptr<network::SimpleURLLoader>& ptr) {
        return ptr.get() == loader;
      });
  if (it != loaders_.end()) {
    loaders_.erase(it);
  }
}
