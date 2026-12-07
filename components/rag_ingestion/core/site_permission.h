// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_RAG_INGESTION_CORE_SITE_PERMISSION_H_
#define COMPONENTS_RAG_INGESTION_CORE_SITE_PERMISSION_H_

#include <optional>
#include <string_view>

#include "base/values.h"
#include "url/gurl.h"

// Whether the user lets Jatter learn a site's login-gated pages. The backend
// keeps it and is the source of truth for it. Each platform's
// RagIngestionService keeps a copy, the RAG_INGESTION content setting, so that
// it can decide without asking the backend every time.
namespace rag_ingestion {

// A site's permission, as the backend has it.
enum class SitePermission { kUndecided, kAllowed, kDenied };

// The backend's names: "undecided", "allowed" and "denied".
std::string_view SitePermissionToString(SitePermission permission);
std::optional<SitePermission> SitePermissionFromString(std::string_view name);

// The site whose permission applies to `url`, as an https URL with no path.
// The backend's normalizeUrl() ignores the scheme, a leading "www." and ports
// 80 and 443, so www.example.com, http://example.com and example.com are one
// site there, with one permission, and must be one setting here too. Invalid
// for a URL the backend doesn't learn from (any scheme but http and https).
GURL CanonicalSiteUrl(const GURL& url);

// The permission in a getIngestionPermission response, or nullopt if
// `response` isn't one: an error's JSON mustn't pass for "undecided".
std::optional<SitePermission> ParsePermissionAnswer(const base::Value& response);

// Whether a setIngestionPermission response says the backend recorded the
// permission.
bool IsPermissionRecorded(const base::Value& response);

}  // namespace rag_ingestion

#endif  // COMPONENTS_RAG_INGESTION_CORE_SITE_PERMISSION_H_
