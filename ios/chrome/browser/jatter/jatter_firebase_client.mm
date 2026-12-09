// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ios/chrome/browser/jatter/jatter_firebase_client.h"

#include "base/base64.h"
#include "base/i18n/time_formatting.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "base/uuid.h"
#include "base/values.h"
#include "components/history/core/browser/history_service.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/prefs/pref_service.h"
#include "ios/chrome/browser/history/model/history_service_factory.h"
#include "ios/chrome/browser/jatter/jatter_encryptor.h"
#include "ios/chrome/browser/jatter/jatter_environment.h"
#import "ios/chrome/browser/jatter/jatter_firebase_tab_helper.h"
#include "ios/chrome/browser/jatter/jatter_token_storage.h"
#include "ios/chrome/browser/shared/model/profile/profile_ios.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/mojom/url_response_head.mojom.h"

static const net::NetworkTrafficAnnotationTag kFirebaseFunctionAnnotation =
    net::DefineNetworkTrafficAnnotation("firebase_function_call", R"(
      semantics {
        sender: "Jatter Firebase function caller"
        description: "Invokes Firebase functions through https endpoints"
        trigger: "User navigates to a web page"
        data: "URL the user navigated to"
        destination: GOOGLE_OWNED_SERVICE
      }
      policy {
        cookies_allowed: NO
        setting: "Not user-configurable"
        policy_exception_justification: "Required for browser history RAG."
      }
    )");

static const net::NetworkTrafficAnnotationTag kFirebaseCustomTokenAnnotation =
    net::DefineNetworkTrafficAnnotation("firebase_custom_token", R"(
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

const char kRagIngestionProfileGuidPref[] = "beacon.rag_ingestion.profile_guid";

// --- Helper Payload Constructor (Matches Desktop Parity) ---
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
                               const std::optional<std::string>& private_key,
                               const std::optional<std::string>& signature) {
  
  base::DictValue url_dict;
  url_dict.Set("url", url_string);
  url_dict.Set("title", title);
  url_dict.Set("visitCount", visit_count);
  url_dict.Set("typedCount", typed_count);
  url_dict.Set("lastVisitTime", last_visit_time_micros);
  url_dict.Set("metadata", metadata.Clone());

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

    if (signature) {
      visit_dict.Set("parkedKeySignature", *signature);
    }
  }

  return visit_dict;
}

JatterFirebaseClient::JatterFirebaseClient() {}
JatterFirebaseClient::~JatterFirebaseClient() {}

void JatterFirebaseClient::Shutdown() {
  history_observations_.RemoveAllObservations();
}

void JatterFirebaseClient::HistoryServiceBeingDeleted(
    history::HistoryService* history_service) {
  if (history_observations_.IsObservingSource(history_service)) {
    history_observations_.RemoveObservation(history_service);
  }
}

void JatterFirebaseClient::StartObservingProfile(ProfileIOS* profile) {
  if (profile->IsOffTheRecord()) return;

  history::HistoryService* history_service =
      ios::HistoryServiceFactory::GetForProfile(profile);

  if (history_service && !history_observations_.IsObservingSource(history_service)) {
    history_observations_.AddObservation(history_service);
    observed_profiles_[history_service] = profile;
  }
}

void JatterFirebaseClient::SetAuthReady() {
  is_auth_ready_ = true;
  for (auto& task : pending_network_tasks_) {
    std::move(task).Run();
  }
  pending_network_tasks_.clear();
}

void JatterFirebaseClient::SignInWithCustomToken(
    ProfileIOS* profile,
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

  auto url_loader_factory = profile->GetSharedURLLoaderFactory();
  loader_ptr->DownloadToString(
      url_loader_factory.get(),
      base::BindOnce(&JatterFirebaseClient::OnCustomTokenResponse,
                     base::Unretained(this), base::Unretained(loader_ptr),
                     profile->AsWeakPtr(), ++custom_token_sequence_),
      1024 * 1024);
}

void JatterFirebaseClient::OnCustomTokenResponse(
    network::SimpleURLLoader* loader,
    base::WeakPtr<ProfileIOS> profile,
    uint64_t sequence,
    std::optional<std::string> response_body) {
  const int net_error = loader->NetError();
  RemoveUrlLoader(loader);

  // A newer token arrived while this one was exchanged: its user is current.
  if (!profile || sequence != custom_token_sequence_) {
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

  JatterTokenStorage::GetOrCreate(profile.get())
      ->SetTokens(*id_token, *refresh_token);
  // Sends the requests that waited for a user.
  SetAuthReady();
}

void JatterFirebaseClient::ExecuteNetworkRequest(ProfileIOS* profile, std::string json_body) {
  JatterFirebaseClient::Invoke(
      profile,
      [profile, json_body]() {
        GURL endpoint(jatter::kLogWebPageVisitUrl);
        auto request = std::make_unique<network::ResourceRequest>();
        request->url = endpoint;
        request->method = "POST";
        request->headers.SetHeader("Content-Type", "application/json");
        JatterFirebaseClient::SetAuthorizationHeader(profile, request.get());

        auto loader = network::SimpleURLLoader::Create(std::move(request), kFirebaseFunctionAnnotation);
        loader->SetAllowHttpErrorResults(true);
        loader->AttachStringForUpload(json_body, "application/json");
        return loader;
      },
      base::BindOnce([](std::optional<std::string> response_body) {}));
}

void JatterFirebaseClient::ExecuteDeleteRequest(ProfileIOS* profile, std::string json_body) {
  JatterFirebaseClient::Invoke(
      profile,
      [profile, json_body]() {
        GURL endpoint(std::string(jatter::kBaseApiUrl) + "/deleteBrowsingVisits");
        auto request = std::make_unique<network::ResourceRequest>();
        request->url = endpoint;
        request->method = "POST";
        request->headers.SetHeader("Content-Type", "application/json");
        JatterFirebaseClient::SetAuthorizationHeader(profile, request.get());

        auto loader = network::SimpleURLLoader::Create(std::move(request), kFirebaseFunctionAnnotation);
        loader->SetAllowHttpErrorResults(true);
        loader->SetRetryOptions(3, network::SimpleURLLoader::RETRY_ON_5XX);
        loader->AttachStringForUpload(json_body, "application/json");
        return loader;
      },
      base::BindOnce([](std::optional<std::string> response_body) {}));
}

void JatterFirebaseClient::OnURLVisitedWithNavigationId(
    history::HistoryService* history_service,
    const history::VisitedURLInfo& visited_url_info) {
  
  if (!visited_url_info.local_navigation_id.has_value()) {
    LOG(WARNING) << "[Jatter-Debug] OnURLVisited: Missing local_navigation_id. Cannot park visit.";
    return;
  }
  int64_t nav_entry_id = static_cast<int64_t>(visited_url_info.local_navigation_id.value());

  const history::URLRow& url_row = visited_url_info.url_row;
  const history::VisitRow& visit_row = visited_url_info.visit_row;

  if (!ui::PageTransitionIsMainFrame(visit_row.transition) ||
      base::StartsWith(url_row.url().spec(), jatter::kAppUrl, base::CompareCase::INSENSITIVE_ASCII)) {
    return;
  }

  ProfileIOS* profile = observed_profiles_[history_service];
  if (!profile) return;

  JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile);
  std::optional<std::string> private_key = storage->GetPrivateKey();
  std::optional<std::string> signature = storage->GetPrivateKeySignature();
  
  std::string decoded_key;
  bool can_encrypt = private_key && base::Base64Decode(*private_key, &decoded_key);

  double visit_time_micros = static_cast<double>((visit_row.visit_time - base::Time::UnixEpoch()).InMicroseconds());
  double last_visit_time_micros = static_cast<double>((url_row.last_visit() - base::Time::UnixEpoch()).InMicroseconds());

  base::DictValue visit_dict = BuildVisitDict(
      visit_row.visit_id, url_row.url().spec(), base::UTF16ToUTF8(url_row.title()), 
      url_row.visit_count(), url_row.typed_count(), last_visit_time_micros, 
      visit_time_micros, visit_row.referring_visit, visit_row.external_referrer_url.spec(),    
      0.0, base::DictValue(), can_encrypt ? private_key : std::nullopt,
      can_encrypt ? signature : std::nullopt
  );

  LOG(INFO) << "[Jatter-Debug] Parking visit for NavID: " << nav_entry_id 
            << " | URL: " << url_row.url().spec();

  pending_visits_[nav_entry_id] = visit_dict.Clone();

  auto duration_it = pending_durations_.find(nav_entry_id);
  if (duration_it != pending_durations_.end()) {
    double parked_duration = duration_it->second;
    pending_durations_.erase(duration_it);
    
    LOG(INFO) << "[Jatter-Debug] Found pre-parked duration for NavID: " << nav_entry_id 
              << " (" << (parked_duration / 1000000.0) << "s). Flushing immediately.";
              
    UpdateActiveDuration(profile, nav_entry_id, parked_duration, /*is_final_flush=*/false);
  }
}

void JatterFirebaseClient::UpdateActiveDuration(ProfileIOS* profile, int64_t nav_entry_id, double duration_micros, bool is_final_flush) {
  LOG(INFO) << "[Jatter-Debug] UpdateActiveDuration called for NavID: " << nav_entry_id 
            << " | Duration: " << (duration_micros / 1000000.0) << "s | is_final_flush: " << is_final_flush;

  auto visit_it = pending_visits_.find(nav_entry_id);
  if (visit_it == pending_visits_.end()) {
    if (is_final_flush) {
      LOG(INFO) << "[Jatter-Debug] NavID " << nav_entry_id << " not found in pending_visits_ during final flush. Dropping duration.";
      pending_durations_.erase(nav_entry_id);
    } else {
      LOG(INFO) << "[Jatter-Debug] NavID " << nav_entry_id << " not yet parked by History. Storing duration in pending_durations_.";
      pending_durations_[nav_entry_id] = duration_micros;
    }
    return;
  }

  std::string profile_guid;
  PrefService* prefs = profile->GetPrefs();
  if (prefs) {
    profile_guid = prefs->GetString(kRagIngestionProfileGuidPref);
    if (profile_guid.empty()) {
      profile_guid = base::Uuid::GenerateRandomV4().AsLowercaseString();
      prefs->SetString(kRagIngestionProfileGuidPref, profile_guid);
    }
  }

  visit_it->second.Set("visitDuration", duration_micros);

  base::DictValue cloned_visit = visit_it->second.Clone();
  std::string parked_signature;
  
  if (const std::string* sig_ptr = cloned_visit.FindString("parkedKeySignature")) {
    parked_signature = *sig_ptr;
    cloned_visit.Remove("parkedKeySignature");
  }

  base::ListValue visits_list;
  visits_list.Append(std::move(cloned_visit)); 

  base::DictValue body;
  body.Set("profileGuid", profile_guid);
  if (!parked_signature.empty()) {
    body.Set("keySignature", parked_signature);
  }
  body.Set("visits", std::move(visits_list));

  std::string json_body;
  base::JSONWriter::Write(body, &json_body);

  LOG(INFO) << "[Jatter-Debug] Dispatching network request with duration updated to " 
            << (duration_micros / 1000000.0) << " seconds.";

  base::OnceClosure task = base::BindOnce(
    &JatterFirebaseClient::ExecuteNetworkRequest,
    base::Unretained(this), profile, std::move(json_body));

  if (is_auth_ready_) {
    std::move(task).Run();
  } else {
    LOG(INFO) << "[Jatter-Debug] Auth not ready. Queuing duration network flush task.";
    pending_network_tasks_.push_back(std::move(task));
  }

  if (is_final_flush) {
    LOG(INFO) << "[Jatter-Debug] Final flush completed. Erasing NavID " << nav_entry_id << " from pending_visits_.";
    pending_visits_.erase(visit_it);
  }
}

void JatterFirebaseClient::OnHistoryDeletions(history::HistoryService* history_service,
                                              const history::DeletionInfo& deletion_info) {
  if (deletion_info.is_from_expiration()) return;

  ProfileIOS* profile = observed_profiles_[history_service];
  if (!profile) return;

  std::string profile_guid;
  PrefService* prefs = profile->GetPrefs();
  if (prefs) {
    profile_guid = prefs->GetString(kRagIngestionProfileGuidPref);
    if (profile_guid.empty()) return;
  }

  std::optional<base::DictValue> range_dict;
  if (deletion_info.IsAllHistory()) {
    range_dict = base::DictValue();
    range_dict->Set("beginTime", 0.0);
    range_dict->Set("endTime", static_cast<double>((base::Time::Now() - base::Time::UnixEpoch()).InMicroseconds()));
  } else if (deletion_info.time_range().IsValid()) {
    range_dict = base::DictValue();
    range_dict->Set("beginTime", static_cast<double>((deletion_info.time_range().begin() - base::Time::UnixEpoch()).InMicroseconds()));
    range_dict->Set("endTime", static_cast<double>((deletion_info.time_range().end() - base::Time::UnixEpoch()).InMicroseconds()));
  }

  std::vector<std::string> all_visit_ids;
  for (const auto& visit_id : deletion_info.deleted_visit_ids()) {
    if (visit_id != 0) all_visit_ids.push_back(base::NumberToString(visit_id));
  }

  if (!range_dict && all_visit_ids.empty()) return;

  const size_t kMaxBatchSize = 5000;
  size_t i = 0;
  bool is_first_chunk = true;

  do {
    base::DictValue body;
    body.Set("profileGuid", profile_guid);

    if (is_first_chunk && range_dict) {
      body.Set("range", range_dict->Clone());
    }

    base::ListValue chunk_ids;
    size_t chunk_end = std::min(i + kMaxBatchSize, all_visit_ids.size());
    for (; i < chunk_end; ++i) {
      chunk_ids.Append(all_visit_ids[i]);
    }

    if (!chunk_ids.empty()) body.Set("visitIds", std::move(chunk_ids));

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

void JatterFirebaseClient::SetAuthorizationHeader(
    ProfileIOS* profile,
    network::ResourceRequest* resource_request) {
  JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile);
  std::string id_token = storage->GetIdToken();
  if (!id_token.empty()) {
    resource_request->headers.SetHeader("Authorization", "Bearer " + id_token);
  }
}

void JatterFirebaseClient::Invoke(
    ProfileIOS* profile,
    JatterFirebaseClient::CreateUrlLoaderCallback url_loader_creator,
    JatterFirebaseClient::ResponseCallback callback,
    bool allow_anonymous) {
  JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile);
  
  if (storage->GetIdToken().empty()) {
    if (!storage->GetRefreshToken().empty()) {
      RefreshAuthToken(profile, url_loader_creator, std::move(callback));
      return;
    }
    if (!allow_anonymous) {
      std::move(callback).Run(std::nullopt);
      return;
    }
  }

  std::unique_ptr<network::SimpleURLLoader> url_loader(url_loader_creator());
  network::SimpleURLLoader* loader_ptr = url_loader.get();

  auto url_loader_factory = profile->GetSharedURLLoaderFactory();
  loaders_.insert(std::move(url_loader));

  loader_ptr->DownloadToString(
      url_loader_factory.get(),
      base::BindOnce(&JatterFirebaseClient::OnResponseReceivedWithRetry,
                     base::Unretained(this), base::Unretained(loader_ptr),
                     profile->AsWeakPtr(),
                     url_loader_creator,
                     std::move(callback),
                     allow_anonymous),
      network::SimpleURLLoader::kMaxBoundedStringDownloadSize);
}

void JatterFirebaseClient::RefreshAuthToken(
    ProfileIOS* profile,
    JatterFirebaseClient::CreateUrlLoaderCallback url_loader_creator,
    JatterFirebaseClient::ResponseCallback callback) {
  JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile);
  std::string refresh_token = storage->GetRefreshToken();

  if (refresh_token.empty()) {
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
  resource_request->headers.SetHeader("Content-Type", "application/x-www-form-urlencoded");

  std::string body = "grant_type=refresh_token&refresh_token=" + refresh_token;

  auto url_loader = network::SimpleURLLoader::Create(
      std::move(resource_request), kFirebaseFunctionAnnotation);
  network::SimpleURLLoader* loader_ptr = url_loader.get();

  loaders_.insert(std::move(url_loader));
  loader_ptr->AttachStringForUpload(body, "application/x-www-form-urlencoded");

  auto url_loader_factory = profile->GetSharedURLLoaderFactory();

  loader_ptr->DownloadToString(
      url_loader_factory.get(),
      base::BindOnce(&JatterFirebaseClient::OnAuthenticationResponseReceived,
                     base::Unretained(this), base::Unretained(loader_ptr),
                     profile->AsWeakPtr(),
                     url_loader_creator,
                     std::move(callback)),
      1024 * 1024);
}

void JatterFirebaseClient::OnResponseReceivedWithRetry(
    network::SimpleURLLoader* loader,
    base::WeakPtr<ProfileIOS> profile,
    JatterFirebaseClient::CreateUrlLoaderCallback url_loader_creator,
    JatterFirebaseClient::ResponseCallback callback,
    bool allow_anonymous,
    std::optional<std::string> response_body) {
  
  if (!profile) {
    RemoveUrlLoader(loader);
    return;
  }

  bool did_attempt_refresh = false;
  int response_code = 0;
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    response_code = loader->ResponseInfo()->headers->response_code();
  }

  bool needs_refresh = false;
  if (response_code == 401 || response_code == 403 || response_code == 500) {
    needs_refresh = true;
  }

  if (!needs_refresh && response_body) {
    std::optional<base::Value> value = 
        base::JSONReader::Read(*response_body, base::JSON_PARSE_CHROMIUM_EXTENSIONS);

    if (value && value->is_dict()) {
      const std::string* status = value->GetDict().FindString("status");
      if (status && *status == "UNAUTHENTICATED") {
        needs_refresh = true;
      }
    }
  }

  // Without a refresh token (a profile the web app hasn't signed in yet,
  // sending anonymously) there's nothing to refresh: the caller gets the
  // response as it is, as for any other failure.
  if (JatterTokenStorage::GetOrCreate(profile.get())
          ->GetRefreshToken()
          .empty()) {
    needs_refresh = false;
  }

  if (needs_refresh) {
    did_attempt_refresh = true;
    if (!is_refreshing_) {
      is_refreshing_ = true;
      RefreshAuthToken(profile.get(), url_loader_creator, std::move(callback));
    } else {
      pending_retries_.push_back(base::BindOnce(
          &JatterFirebaseClient::Invoke, 
          base::Unretained(this),
          profile.get(), 
          url_loader_creator, 
          std::move(callback),
          allow_anonymous));
    }
  }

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
    base::WeakPtr<ProfileIOS> profile,
    JatterFirebaseClient::CreateUrlLoaderCallback url_loader_creator,
    JatterFirebaseClient::ResponseCallback callback,
    std::optional<std::string> response_body) {
  
  if (!profile) {
    RemoveUrlLoader(loader);
    return;
  }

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

        JatterTokenStorage* storage = JatterTokenStorage::GetOrCreate(profile.get());
        storage->SetTokens(*id_token, *refresh_token);

        auto url_loader = url_loader_creator();
        network::SimpleURLLoader* loader_ptr = url_loader.get();

        loaders_.insert(std::move(url_loader));
        auto url_loader_factory = profile->GetSharedURLLoaderFactory();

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

void JatterFirebaseClient::LogBulkWebPageVisits(ProfileIOS* profile,
                                                base::ListValue visits_list) {
  if (!profile || profile->IsOffTheRecord() || visits_list.empty()) {
    return;
  }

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

  std::string decoded_key;
  bool can_encrypt =
      private_key && base::Base64Decode(*private_key, &decoded_key);

  const size_t kMaxBatchSize = 2000;
  base::ListValue current_batch;

  auto flush_batch = [&]() {
    if (current_batch.empty()) {
      return;
    }
    base::DictValue body;
    body.Set("profileGuid", profile_guid);
    if (can_encrypt && signature) {
      body.Set("keySignature", *signature);
    }
    body.Set("visits", std::move(current_batch));

    std::string json_body;
    base::JSONWriter::Write(body, &json_body);

    base::OnceClosure task = base::BindOnce(
        &JatterFirebaseClient::ExecuteNetworkRequest, base::Unretained(this),
        profile, std::move(json_body));

    if (is_auth_ready_) {
      std::move(task).Run();
    } else {
      pending_network_tasks_.push_back(std::move(task));
    }
    current_batch = base::ListValue();
  };

  for (auto& visit_val : visits_list) {
    if (!visit_val.is_dict()) {
      continue;
    }

    base::DictValue& visit_dict = visit_val.GetDict();

    if (can_encrypt) {
      base::DictValue* url_dict = visit_dict.FindDict("url");
      if (url_dict) {
        std::string unencrypted_url_json;
        base::JSONWriter::Write(*url_dict, &unencrypted_url_json);
        url_dict->Set("encrypted",
                      JatterEncryptor::Encrypt(unencrypted_url_json, decoded_key));
      }

      base::DictValue visit_encrypt_payload;
      if (url_dict) {
        if (const std::string* visit_url = url_dict->FindString("url")) {
          visit_encrypt_payload.Set("url", *visit_url);
        }
      }
      if (const std::string* ext_ref =
              visit_dict.FindString("external_referrer_url")) {
        visit_encrypt_payload.Set("external_referrer_url", *ext_ref);
      }

      std::string unencrypted_visit_json;
      base::JSONWriter::Write(visit_encrypt_payload, &unencrypted_visit_json);
      visit_dict.Set("encrypted",
                     JatterEncryptor::Encrypt(unencrypted_visit_json, decoded_key));
    }

    current_batch.Append(std::move(visit_val));
    if (current_batch.size() >= kMaxBatchSize) {
      flush_batch();
    }
  }

  flush_batch();
}

void JatterFirebaseClient::UploadImportedHistory(ProfileIOS* profile) {
  if (!profile || profile->IsOffTheRecord()) {
    return;
  }

  history::HistoryService* history_service =
      ios::HistoryServiceFactory::GetForProfile(profile);
  if (!history_service) {
    return;
  }

  history::QueryOptions options;
  options.begin_time = base::Time::Now() - base::Days(90);
  options.max_count = 10000;

  history_service->QueryHistory(
      std::u16string(), options,
      base::BindOnce(&JatterFirebaseClient::OnHistoryQueriedForBulkUpload,
                     weak_ptr_factory_.GetWeakPtr(), profile->AsWeakPtr()),
      &task_tracker_);
}

void JatterFirebaseClient::OnHistoryQueriedForBulkUpload(
    base::WeakPtr<ProfileIOS> weak_profile,
    history::QueryResults results) {
  if (!weak_profile || results.empty()) {
    return;
  }

  base::ListValue visits_list;
  for (const auto& result : results) {
    const std::string url_spec = result.url().spec();
    if (base::StartsWith(url_spec, jatter::kAppUrl,
                         base::CompareCase::INSENSITIVE_ASCII)) {
      continue;
    }

    double visit_time_micros = static_cast<double>(
        (result.visit_time() - base::Time::UnixEpoch()).InMicroseconds());
    double last_visit_time_micros = static_cast<double>(
        (result.last_visit() - base::Time::UnixEpoch()).InMicroseconds());

    // Pass std::nullopt for key/signature here; LogBulkWebPageVisits handles encryption.
    visits_list.Append(BuildVisitDict(
        /*visit_id=*/result.id(), url_spec, base::UTF16ToUTF8(result.title()),
        result.visit_count(), result.typed_count(), last_visit_time_micros,
        visit_time_micros, /*from_visit=*/0, /*external_referrer_url=*/"",
        /*visit_duration_micros=*/0.0, base::DictValue(), std::nullopt,
        std::nullopt));
  }

  LOG(INFO) << "[Jatter-SafariImport] Uploading " << visits_list.size()
            << " imported history entries.";
  LogBulkWebPageVisits(weak_profile.get(), std::move(visits_list));
}
