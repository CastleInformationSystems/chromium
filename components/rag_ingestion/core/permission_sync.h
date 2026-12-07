// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_RAG_INGESTION_CORE_PERMISSION_SYNC_H_
#define COMPONENTS_RAG_INGESTION_CORE_PERMISSION_SYNC_H_

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "components/rag_ingestion/core/site_permission.h"
#include "url/gurl.h"

class PrefRegistrySimple;
class PrefService;

// Keeps the browser's copy of the site permissions (see site_permission.h)
// and the backend's in step, as the user changes them here.
namespace rag_ingestion {

// The choices waiting for the backend: site URL to permission name.
inline constexpr char kPendingPermissionWritesPref[] =
    "jatter.rag_ingestion.pending_permission_writes";
// The Jatter user whose permissions the copy holds.
inline constexpr char kPermissionsOwnerPref[] =
    "jatter.rag_ingestion.permissions_owner";

void RegisterPermissionSyncPrefs(PrefRegistrySimple* registry);

// Whether the copied permissions are those of `uid`, the signed-in Jatter
// user, making them theirs if they had no owner yet. False means they were
// another user's, and must be forgotten. True for an empty `uid`: nobody is
// signed in to say otherwise.
bool ClaimPermissionsForUser(PrefService* prefs, const std::string& uid);

// Tells the backend the permissions the user chooses in this browser. Each
// site has at most one request in flight, and the next waits for its answer,
// so the backend records choices in the order they were made. A choice stays
// in prefs until the backend confirms it: one lost to a network error, a
// missing sign-in or the browser quitting is sent again later. Until then it
// stands for the user's latest word, which a backend answer may predate.
class PermissionWriteQueue {
 public:
  // Runs with whether the backend recorded the permission.
  using SendCallback = base::OnceCallback<void(bool recorded)>;
  // Sends a site's permission to the backend.
  using Sender = base::RepeatingCallback<
      void(const GURL& site, SitePermission permission, SendCallback done)>;

  // After a failure, everything waiting is sent again after this long,
  // doubling up to kMaxRetryDelay.
  static constexpr base::TimeDelta kFirstRetryDelay = base::Seconds(30);
  static constexpr base::TimeDelta kMaxRetryDelay = base::Minutes(30);

  // `prefs` must have RegisterPermissionSyncPrefs()'s prefs and outlive this.
  // Nothing is sent until Add() or SendAll().
  PermissionWriteQueue(PrefService* prefs, Sender sender);
  PermissionWriteQueue(const PermissionWriteQueue&) = delete;
  PermissionWriteQueue& operator=(const PermissionWriteQueue&) = delete;
  ~PermissionWriteQueue();

  // The user chose `permission` for `site`, a CanonicalSiteUrl().
  void Add(const GURL& site, SitePermission permission);

  // The user's choice for `site` that the backend hasn't confirmed yet.
  std::optional<SitePermission> GetPending(const GURL& site) const;

  // Changes when the user chooses a permission for `site` and on Clear(). A
  // backend answer requested at an older version may predate the choice.
  uint64_t GetVersion(const GURL& site) const;

  // Runs `callback` with true once the backend has confirmed every choice for
  // `site`, or with false when sending one fails. Sends now rather than at
  // the next retry, since something is waiting.
  void WhenSent(const GURL& site, base::OnceCallback<void(bool sent)> callback);

  // Sends every waiting choice now rather than at the next retry: at startup,
  // and when a user signs in.
  void SendAll();

  // Forgets every waiting choice, and the answers to requests in flight: they
  // were another user's.
  void Clear();

 private:
  struct SiteState {
    SiteState();
    SiteState(SiteState&&);
    SiteState& operator=(SiteState&&);
    ~SiteState();

    bool sending = false;
    std::vector<base::OnceCallback<void(bool)>> waiters;
  };

  void Send(const GURL& site);
  void OnSent(const GURL& site,
              SitePermission sent,
              uint64_t clear_count,
              bool recorded);
  void Settle(const GURL& site, bool sent);
  void ScheduleRetry();

  const raw_ptr<PrefService> prefs_;
  const Sender sender_;
  std::map<GURL, SiteState> sites_;

  std::map<GURL, uint64_t> versions_;
  uint64_t last_version_ = 0;
  uint64_t cleared_version_ = 0;
  // Answers to requests sent before the last Clear() are ignored.
  uint64_t clear_count_ = 0;

  base::OneShotTimer retry_timer_;
  base::TimeDelta retry_delay_ = kFirstRetryDelay;

  base::WeakPtrFactory<PermissionWriteQueue> weak_factory_{this};
};

}  // namespace rag_ingestion

#endif  // COMPONENTS_RAG_INGESTION_CORE_PERMISSION_SYNC_H_
