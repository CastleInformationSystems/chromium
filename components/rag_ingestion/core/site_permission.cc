// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/rag_ingestion/core/site_permission.h"

#include <string>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "url/origin.h"
#include "url/url_constants.h"

namespace rag_ingestion {

std::string_view SitePermissionToString(SitePermission permission) {
  switch (permission) {
    case SitePermission::kUndecided:
      return "undecided";
    case SitePermission::kAllowed:
      return "allowed";
    case SitePermission::kDenied:
      return "denied";
  }
}

std::optional<SitePermission> SitePermissionFromString(std::string_view name) {
  if (name == "undecided") {
    return SitePermission::kUndecided;
  }
  if (name == "allowed") {
    return SitePermission::kAllowed;
  }
  if (name == "denied") {
    return SitePermission::kDenied;
  }
  return std::nullopt;
}

GURL CanonicalSiteUrl(const GURL& url) {
  // Unwraps blob: and filesystem: URLs.
  const url::Origin origin = url::Origin::Create(url);
  if (origin.opaque() || (origin.scheme() != url::kHttpScheme &&
                          origin.scheme() != url::kHttpsScheme)) {
    return GURL();
  }
  std::string_view host = origin.host();
  if (base::StartsWith(host, "www.")) {
    host.remove_prefix(4);
  }
  if (host.empty()) {
    return GURL();
  }
  std::string spec = base::StrCat({url::kHttpsScheme, "://", host});
  // Whatever the scheme, as the backend does.
  const uint16_t port = origin.port();
  if (port != 80 && port != 443) {
    base::StrAppend(&spec, {":", base::NumberToString(port)});
  }
  GURL site(spec + "/");
  return site.is_valid() ? site : GURL();
}

std::optional<SitePermission> ParsePermissionAnswer(
    const base::Value& response) {
  const base::DictValue* dict = response.GetIfDict();
  if (!dict || !dict->FindString("canonicalHost")) {
    return std::nullopt;
  }
  const std::string* permission = dict->FindString("permission");
  return permission ? SitePermissionFromString(*permission) : std::nullopt;
}

bool IsPermissionRecorded(const base::Value& response) {
  const base::DictValue* dict = response.GetIfDict();
  const std::string* site_id = dict ? dict->FindString("siteId") : nullptr;
  return site_id && !site_id->empty();
}

}  // namespace rag_ingestion
