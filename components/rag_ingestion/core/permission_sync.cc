// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/rag_ingestion/core/permission_sync.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/sequenced_task_runner.h"
#include "base/values.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"

namespace rag_ingestion {

void RegisterPermissionSyncPrefs(PrefRegistrySimple* registry) {
  registry->RegisterDictionaryPref(kPendingPermissionWritesPref);
  registry->RegisterStringPref(kPermissionsOwnerPref, std::string());
}

bool ClaimPermissionsForUser(PrefService* prefs, const std::string& uid) {
  if (uid.empty()) {
    return true;
  }
  const std::string owner = prefs->GetString(kPermissionsOwnerPref);
  if (owner == uid) {
    return true;
  }
  prefs->SetString(kPermissionsOwnerPref, uid);
  // Settings from before the owner was recorded are taken to be this user's.
  return owner.empty();
}

PermissionWriteQueue::SiteState::SiteState() = default;
PermissionWriteQueue::SiteState::SiteState(SiteState&&) = default;
PermissionWriteQueue::SiteState& PermissionWriteQueue::SiteState::operator=(
    SiteState&&) = default;
PermissionWriteQueue::SiteState::~SiteState() = default;

PermissionWriteQueue::PermissionWriteQueue(PrefService* prefs, Sender sender)
    : prefs_(prefs), sender_(std::move(sender)) {}

PermissionWriteQueue::~PermissionWriteQueue() = default;

void PermissionWriteQueue::Add(const GURL& site, SitePermission permission) {
  if (!site.is_valid()) {
    return;
  }
  ScopedDictPrefUpdate(prefs_, kPendingPermissionWritesPref)
      ->Set(site.spec(), SitePermissionToString(permission));
  versions_[site] = ++last_version_;
  Send(site);
}

std::optional<SitePermission> PermissionWriteQueue::GetPending(
    const GURL& site) const {
  const std::string* name =
      prefs_->GetDict(kPendingPermissionWritesPref).FindString(site.spec());
  return name ? SitePermissionFromString(*name) : std::nullopt;
}

uint64_t PermissionWriteQueue::GetVersion(const GURL& site) const {
  auto it = versions_.find(site);
  return std::max(it == versions_.end() ? 0 : it->second, cleared_version_);
}

void PermissionWriteQueue::WhenSent(
    const GURL& site,
    base::OnceCallback<void(bool sent)> callback) {
  if (!GetPending(site)) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(callback), true));
    return;
  }
  sites_[site].waiters.push_back(std::move(callback));
  Send(site);
}

void PermissionWriteQueue::SendAll() {
  retry_timer_.Stop();
  std::vector<GURL> sites;
  std::vector<std::string> unreadable;
  for (const auto [key, value] : prefs_->GetDict(kPendingPermissionWritesPref)) {
    GURL site(key);
    if (site.is_valid() && value.is_string() &&
        SitePermissionFromString(value.GetString())) {
      sites.push_back(std::move(site));
    } else {
      unreadable.push_back(key);
    }
  }
  if (!unreadable.empty()) {
    ScopedDictPrefUpdate update(prefs_, kPendingPermissionWritesPref);
    for (const std::string& key : unreadable) {
      update->Remove(key);
    }
  }
  for (const GURL& site : sites) {
    Send(site);
  }
}

void PermissionWriteQueue::Clear() {
  ++clear_count_;
  cleared_version_ = ++last_version_;
  versions_.clear();
  prefs_->ClearPref(kPendingPermissionWritesPref);
  retry_timer_.Stop();
  retry_delay_ = kFirstRetryDelay;
  for (auto& [site, state] : std::exchange(sites_, {})) {
    for (auto& waiter : state.waiters) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(std::move(waiter), false));
    }
  }
}

void PermissionWriteQueue::Send(const GURL& site) {
  std::optional<SitePermission> pending = GetPending(site);
  if (!pending) {
    Settle(site, true);
    return;
  }
  SiteState& state = sites_[site];
  if (state.sending) {
    // OnSent() sends the latest choice when this one is answered.
    return;
  }
  state.sending = true;
  // The sender may answer before it returns: `state` isn't used after this.
  sender_.Run(site, *pending,
              base::BindOnce(&PermissionWriteQueue::OnSent,
                             weak_factory_.GetWeakPtr(), site, *pending,
                             clear_count_));
}

void PermissionWriteQueue::OnSent(const GURL& site,
                                  SitePermission sent,
                                  uint64_t clear_count,
                                  bool recorded) {
  if (clear_count != clear_count_) {
    return;
  }
  sites_[site].sending = false;
  if (GetPending(site) != sent) {
    // The user chose again meanwhile. Whether or not this one was recorded,
    // the latest goes next, so it's the one the backend ends with.
    Send(site);
    return;
  }
  if (recorded) {
    retry_delay_ = kFirstRetryDelay;
    ScopedDictPrefUpdate(prefs_, kPendingPermissionWritesPref)
        ->Remove(site.spec());
    Settle(site, true);
    return;
  }
  Settle(site, false);
  ScheduleRetry();
}

void PermissionWriteQueue::Settle(const GURL& site, bool sent) {
  auto it = sites_.find(site);
  if (it == sites_.end()) {
    return;
  }
  std::vector<base::OnceCallback<void(bool)>> waiters =
      std::move(it->second.waiters);
  if (!it->second.sending) {
    sites_.erase(it);
  }
  // Not from inside the sender's answer: a waiter may start another send.
  for (auto& waiter : waiters) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(waiter), sent));
  }
}

void PermissionWriteQueue::ScheduleRetry() {
  if (retry_timer_.IsRunning()) {
    return;
  }
  retry_timer_.Start(FROM_HERE, retry_delay_,
                     base::BindOnce(&PermissionWriteQueue::SendAll,
                                    base::Unretained(this)));
  retry_delay_ = std::min(retry_delay_ * 2, kMaxRetryDelay);
}

}  // namespace rag_ingestion
