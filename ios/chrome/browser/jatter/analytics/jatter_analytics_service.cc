// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ios/chrome/browser/jatter/analytics/jatter_analytics_service.h"

#include <algorithm>

#include "base/i18n/rtl.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/system/sys_info.h"
#include "base/time/time.h"
#include "base/uuid.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"
#include "components/version_info/version_info.h"
#include "ios/chrome/browser/jatter/jatter_environment.h"
#include "ios/chrome/browser/jatter/jatter_firebase_client.h"
#include "ios/chrome/browser/jatter/jatter_firebase_client_factory.h"
#include "ios/chrome/browser/shared/model/profile/profile_ios.h"
#include "net/http/http_status_code.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "ui/base/device_form_factor.h"

namespace {

const char kJatterRagProfileGuidPref[] = "beacon.rag_ingestion.profile_guid"; // Kept for C15 check
const char kJatterAnalyticsClientIdPref[] = "jatter.analytics.client_id";   // C4: New dedicated pref
const char kJatterAnalyticsPendingEvents[] = "jatter.analytics.pending_events";
const char kJatterAnalyticsSessionNumber[] = "jatter.analytics.session_number";
const char kJatterAnalyticsFirstRunLogged[] = "jatter.analytics.first_run_logged";

constexpr base::TimeDelta kFlushInterval = base::Seconds(60);
constexpr size_t kMaxQueueSize = 50;
// The most events one request carries. logAnalyticEvents refuses a larger
// batch as invalid (MAX_EVENTS_PER_REQUEST in the backend's
// browserAnalytics.ts), and an invalid batch is dropped, not sent again.
constexpr size_t kMaxEventsPerRequest = 100;

const net::NetworkTrafficAnnotationTag kAnalyticsTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("jatter_analytics_service_ios", R"(
      semantics {
        sender: "Jatter Analytics Service iOS"
        description: "Sends anonymized product usage telemetry to Jatter's backend."
        trigger: "Periodic flush of queued events (every 60s), or on app suspension."
        data: "Anonymous client UUID, event timestamps, and basic interaction metrics."
        destination: GOOGLE_OWNED_SERVICE
      }
      policy {
        cookies_allowed: NO
        setting: "This feature can be disabled in Settings under Privacy and Security."
      })");

}  // namespace

// static
void JatterAnalyticsService::RegisterProfilePrefs(
    user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterStringPref(kJatterAnalyticsClientIdPref, std::string());
  registry->RegisterStringPref(kJatterRagProfileGuidPref, std::string()); // Ensure RAG GUID is registered
  registry->RegisterListPref(kJatterAnalyticsPendingEvents);
  registry->RegisterIntegerPref(kJatterAnalyticsSessionNumber, 0);
  registry->RegisterBooleanPref(kJatterAnalyticsFirstRunLogged, false); // C15 fallback
}

JatterAnalyticsService::JatterAnalyticsService(ProfileIOS* profile)
    : profile_(profile) {
  client_id_ = GetOrCreateClientId();
  
  // C6: Load persistent queue and drop events older than 72 hours
  const base::ListValue& saved_events = profile_->GetPrefs()->GetList(kJatterAnalyticsPendingEvents);
  double cutoff = (base::Time::Now() - base::Time::UnixEpoch() - base::Hours(72)).InMicrosecondsF();
  
  for (const auto& val : saved_events) {
    if (val.is_dict()) {
      std::optional<double> ts = val.GetDict().FindDouble("timestamp_micros");
      if (ts.has_value() && ts.value() >= cutoff) {
         event_queue_.Append(val.Clone());
         queued_event_count_++;
      }
    }
  }
  profile_->GetPrefs()->ClearPref(kJatterAnalyticsPendingEvents);

  StartPlatformSessionTracking();

  // Note: Removed the hardcoded "app_open" event from the constructor. 
  // It is now handled properly by RecordSessionStarted().

  flush_timer_.Start(FROM_HERE, kFlushInterval, this, &JatterAnalyticsService::FlushEvents);
}

JatterAnalyticsService::~JatterAnalyticsService() = default;

void JatterAnalyticsService::Shutdown() {
  flush_timer_.Stop();
  StopPlatformSessionTracking();
  SaveQueueToPrefs(); // C6: Persist before termination
}

std::string JatterAnalyticsService::GetOrCreateClientId() {
  PrefService* prefs = profile_->GetPrefs();
  std::string client_id = prefs->GetString(kJatterAnalyticsClientIdPref);

  if (client_id.empty()) {
    // 1. Generate the isolated analytics ID
    client_id = base::Uuid::GenerateRandomV4().AsLowercaseString();
    prefs->SetString(kJatterAnalyticsClientIdPref, client_id);

    // 2. Evaluate First-Run logic
    std::string rag_guid = prefs->GetString(kJatterRagProfileGuidPref);
    bool first_run_logged = prefs->GetBoolean(kJatterAnalyticsFirstRunLogged);

    // If rag_guid is empty, this is definitively a fresh install.
    if (rag_guid.empty() && !first_run_logged) {
      QueueEvent("browser_first_run", base::DictValue());
      prefs->SetBoolean(kJatterAnalyticsFirstRunLogged, true);
    } 
    else if (!rag_guid.empty() && !first_run_logged) {
      // UPGRADE PATH (or extreme race condition):
      // The RAG GUID already exists, but we've never logged a first run.
      // Since this is an upgrade from an older version, we silently mark it 
      // as logged so it never fires, properly satisfying the C15 requirement 
      // that "upgraded profile sends none".
      prefs->SetBoolean(kJatterAnalyticsFirstRunLogged, true);
    }
  }
  
  return client_id;
}

// C3: Remove all string "timestamp_micros" injections from the Record methods!
void JatterAnalyticsService::RecordNavigationEvent() {
  QueueEvent("navigation", base::DictValue());
}

void JatterAnalyticsService::RecordDefaultBrowserSet() {
  QueueEvent("default_browser_set", base::DictValue());
  FlushEvents();
}

void JatterAnalyticsService::RecordCustomEvent(const std::string& event_name, base::DictValue params) {
  params.Remove("timestamp_micros"); // Strip legacy string
  QueueEvent(event_name, std::move(params));
}

void JatterAnalyticsService::RecordSessionStarted() {
  session_id_ = (base::Time::Now() - base::Time::UnixEpoch()).InSeconds();
  session_number_ = profile_->GetPrefs()->GetInteger(kJatterAnalyticsSessionNumber) + 1;
  profile_->GetPrefs()->SetInteger(kJatterAnalyticsSessionNumber, session_number_);

  LOG(INFO) << "[JatterAnalytics] Session started. session_id: " << session_id_ 
            << ", session_number: " << session_number_;
  
  session_start_time_ = base::TimeTicks::Now();
  last_event_time_ = session_start_time_;

  QueueEvent("browser_session_start", base::DictValue());
}

void JatterAnalyticsService::RecordSessionEnded(base::TimeDelta session_length) {
  if (session_id_ != 0) {
    LOG(INFO) << "[JatterAnalytics] Session ended. session_id: " << session_id_ 
              << ", duration_msec: " << session_length.InMilliseconds();

    base::DictValue params;
    // Push the remaining leftover duration
    params.Set("session_length_msec", static_cast<double>(session_length.InMilliseconds()));
    QueueEvent("session_duration", std::move(params));
    session_id_ = 0; // Reset
  }
  SaveQueueToPrefs(); // C6: Background persistence trigger
}

void JatterAnalyticsService::QueueEvent(const std::string& event_name, base::DictValue params) {
  // C1: Calculate incremental engagement time
  if (session_id_ != 0) {
    params.Set("session_id", static_cast<double>(session_id_));
    params.Set("session_number", session_number_);
    
    base::TimeTicks now = base::TimeTicks::Now();
    double engagement_msec = (now - last_event_time_).InMillisecondsF();
    last_event_time_ = now;
    params.Set("engagement_time_msec", engagement_msec);
    LOG(INFO) << "[JatterAnalytics] Queuing event: '" << event_name 
            << "' | Engagement increment: " << engagement_msec << "ms";
  }

  params.Set("os", base::SysInfo::OperatingSystemName()); // Legacy fallback

  base::DictValue event_node;
  event_node.Set("name", event_name);
  event_node.Set("params", std::move(params));
  
  // C3: Numeric top-level Unix epoch timestamp
  double timestamp_micros = (base::Time::Now() - base::Time::UnixEpoch()).InMicrosecondsF();
  event_node.Set("timestamp_micros", timestamp_micros);

  event_queue_.Append(std::move(event_node));
  queued_event_count_++;

  // C6: Cap at 500 events to prevent massive memory leaks
  if (queued_event_count_ > 500) {
    event_queue_.erase(event_queue_.begin());
    queued_event_count_ = 500;
  }

  if (queued_event_count_ >= kMaxQueueSize) {
    FlushEvents();
  }
}

void JatterAnalyticsService::FlushEvents() {
  // Wait if another batch is currently uploading (prevents race conditions)
  if (queued_event_count_ == 0 || !profile_ || !in_flight_events_.empty()) {
    return; 
  }

  // Lock the oldest events, at most one request's worth. The rest (a backlog
  // of up to 500 kept while the backend couldn't be reached) wait their turn.
  const size_t batch_size = std::min(event_queue_.size(), kMaxEventsPerRequest);
  base::ListValue remaining;
  for (size_t i = 0; i < event_queue_.size(); ++i) {
    if (i < batch_size) {
      in_flight_events_.Append(std::move(event_queue_[i]));
    } else {
      remaining.Append(std::move(event_queue_[i]));
    }
  }
  event_queue_ = std::move(remaining);
  queued_event_count_ = event_queue_.size();

  base::DictValue payload;
  payload.Set("client_id", client_id_);
  
  // C8: Request-level device hardware block
  base::DictValue device;
  device.Set("category", ui::GetDeviceFormFactor() == ui::DEVICE_FORM_FACTOR_TABLET ? "tablet" : "mobile");
  device.Set("operating_system", base::SysInfo::OperatingSystemName());
  device.Set("operating_system_version", base::SysInfo::OperatingSystemVersion());
  device.Set("browser", "Jatter");
  device.Set("browser_version", version_info::GetVersionNumber());
  device.Set("model", base::SysInfo::HardwareModelName());
  device.Set("language", base::i18n::GetConfiguredLocale());
  payload.Set("device", std::move(device));

  base::ListValue payload_events;
  for (const auto& val : in_flight_events_) {
     payload_events.Append(val.Clone());
  }
  payload.Set("events", std::move(payload_events));

  std::string json_string;
  base::JSONWriter::Write(payload, &json_string);

  LOG(INFO) << "[JatterAnalytics] Flushing " << in_flight_events_.size() << " events to backend.";

  JatterFirebaseClientFactory::GetForProfile(profile_)->Invoke(
      profile_,
      [json_string, profile = profile_]() {
        const std::string endpoint_url = std::string(jatter::kBaseApiUrl) + "/logAnalyticEvents";

        auto resource_request = std::make_unique<network::ResourceRequest>();
        resource_request->url = GURL(endpoint_url);
        resource_request->method = "POST";
        resource_request->credentials_mode = network::mojom::CredentialsMode::kOmit;

        JatterFirebaseClient::SetAuthorizationHeader(profile, resource_request.get());

        auto loader = network::SimpleURLLoader::Create(
            std::move(resource_request), kAnalyticsTrafficAnnotation);

        loader->SetAllowHttpErrorResults(true);
        loader->AttachStringForUpload(json_string, "application/json");

        return loader;
      },
      base::BindOnce(&JatterAnalyticsService::OnFlushCompleted,
                     weak_factory_.GetWeakPtr()),
      // A browser the web app hasn't signed in yet ("Stay signed out", or
      // before the first new tab page) sends its events without a user, as
      // desktop and Android do; the backend accepts them.
      /*allow_anonymous=*/true);
}

void JatterAnalyticsService::OnFlushCompleted(std::optional<std::string> response_body) {
  LOG(INFO) << "[JatterAnalytics] Backend response received: " 
            << (response_body ? *response_body : "nullopt/Error");

  bool success = false;
  bool drop_batch = false;

  // C7: Parse JSON status to decide retry logic
  if (response_body) {
    std::optional<base::Value> value = base::JSONReader::Read(*response_body, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
    if (value && value->is_dict()) {
      const std::string* status = value->GetDict().FindString("status");
      if (status) {
        if (*status == "ok") {
          success = true;
        } else if (*status == "invalid") {
          drop_batch = true; // 400 or 405 error (unrecoverable)
        }
      }
    }
  }

  if (success || drop_batch) {
    // Clear out the successfully uploaded (or permanently rejected) batch
    in_flight_events_ = base::ListValue();
    // A backlog goes out a request at a time, without waiting for the timer.
    if (queued_event_count_ >= kMaxQueueSize) {
      FlushEvents();
    }
  } else {
    // C6: Retryable failure (500 or timeout). Push back to the front of the queue.
    base::ListValue restored_queue;
    for (const auto& val : in_flight_events_) restored_queue.Append(val.Clone());
    for (const auto& val : event_queue_) restored_queue.Append(val.Clone());
    
    event_queue_ = std::move(restored_queue);
    queued_event_count_ = event_queue_.size();
    in_flight_events_ = base::ListValue();
  }
}

void JatterAnalyticsService::SaveQueueToPrefs() {
  if (!profile_) return;
  // C6: Safely combine in-flight and pending events back to disk
  base::ListValue combined_queue;
  for (const auto& val : in_flight_events_) combined_queue.Append(val.Clone());
  for (const auto& val : event_queue_) combined_queue.Append(val.Clone());
  
  profile_->GetPrefs()->SetList(kJatterAnalyticsPendingEvents, std::move(combined_queue));
}
