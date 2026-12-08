// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/rag_ingestion/core/site_permission.h"

#include "base/json/json_reader.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace rag_ingestion {
namespace {

std::string Site(const std::string& url) {
  return CanonicalSiteUrl(GURL(url)).spec();
}

base::Value Json(const std::string& json) {
  return base::JSONReader::Read(json, base::JSON_PARSE_RFC).value();
}

// The backend's normalizeUrl() makes these one site, so they must share one
// permission here.
TEST(SitePermissionTest, AddressesOfOneSiteShareIt) {
  EXPECT_EQ("https://example.com/", Site("https://example.com/inbox?x=1#y"));
  EXPECT_EQ("https://example.com/", Site("https://www.example.com/inbox"));
  EXPECT_EQ("https://example.com/", Site("http://example.com/"));
  EXPECT_EQ("https://example.com/", Site("http://www.example.com/"));
  EXPECT_EQ("https://example.com/", Site("HTTPS://WWW.EXAMPLE.COM/"));
}

TEST(SitePermissionTest, PortsEightyAndFourFortyThreeAreDropped) {
  EXPECT_EQ("https://example.com/", Site("https://example.com:80/"));
  EXPECT_EQ("https://example.com/", Site("http://example.com:443/"));
  EXPECT_EQ("https://example.com:8080/", Site("http://example.com:8080/"));
  EXPECT_EQ("https://example.com:8443/", Site("https://www.example.com:8443/"));
}

TEST(SitePermissionTest, OtherSubdomainsAreOtherSites) {
  EXPECT_EQ("https://mail.example.com/", Site("https://mail.example.com/"));
  EXPECT_EQ("https://www2.example.com/", Site("https://www2.example.com/"));
  EXPECT_EQ("https://mail.www.example.com/",
            Site("https://mail.www.example.com/"));
}

TEST(SitePermissionTest, WrappedUrlsAreTheirSite) {
  EXPECT_EQ("https://example.com/",
            Site("blob:https://www.example.com/0e3a1c2b-uuid"));
  EXPECT_EQ("https://example.com/",
            Site("filesystem:https://example.com/temporary/file.txt"));
}

TEST(SitePermissionTest, UnlearnableUrlsHaveNoSite) {
  EXPECT_FALSE(CanonicalSiteUrl(GURL("chrome://settings/")).is_valid());
  EXPECT_FALSE(CanonicalSiteUrl(GURL("file:///tmp/a.html")).is_valid());
  EXPECT_FALSE(CanonicalSiteUrl(GURL("data:text/html,hi")).is_valid());
  EXPECT_FALSE(CanonicalSiteUrl(GURL("about:blank")).is_valid());
  EXPECT_FALSE(CanonicalSiteUrl(GURL()).is_valid());
}

TEST(SitePermissionTest, NamesRoundTrip) {
  for (SitePermission permission :
       {SitePermission::kUndecided, SitePermission::kAllowed,
        SitePermission::kDenied}) {
    EXPECT_EQ(permission,
              SitePermissionFromString(SitePermissionToString(permission)));
  }
  EXPECT_FALSE(SitePermissionFromString("blocked"));
  EXPECT_FALSE(SitePermissionFromString(""));
}

TEST(SitePermissionTest, ReadsTheBackendsAnswer) {
  EXPECT_EQ(SitePermission::kAllowed,
            ParsePermissionAnswer(Json(R"({"siteId": "a",
                "permission": "allowed", "canonicalHost": "example.com"})")));
  EXPECT_EQ(SitePermission::kDenied,
            ParsePermissionAnswer(Json(
                R"({"permission": "denied", "canonicalHost": "example.com"})")));
  // A site the backend has no record of, such as one deleted in the web app.
  EXPECT_EQ(SitePermission::kUndecided,
            ParsePermissionAnswer(Json(R"({"siteId": "",
                "permission": "undecided", "canonicalHost": "example.com"})")));
}

TEST(SitePermissionTest, ErrorsAreNotAnswers) {
  EXPECT_FALSE(ParsePermissionAnswer(
      Json(R"({"error": {"code": 429, "status": "RESOURCE_EXHAUSTED"}})")));
  EXPECT_FALSE(ParsePermissionAnswer(Json(R"({"status": "UNAUTHENTICATED"})")));
  EXPECT_FALSE(ParsePermissionAnswer(Json(R"({"permission": "allowed"})")));
  EXPECT_FALSE(ParsePermissionAnswer(
      Json(R"({"permission": "maybe", "canonicalHost": "example.com"})")));
  EXPECT_FALSE(ParsePermissionAnswer(Json(R"(["allowed"])")));
}

TEST(SitePermissionTest, RecordedOnlyWithASiteId) {
  EXPECT_TRUE(IsPermissionRecorded(Json(R"({"siteId": "5f2a"})")));
  EXPECT_FALSE(IsPermissionRecorded(Json(R"({"siteId": ""})")));
  EXPECT_FALSE(IsPermissionRecorded(Json(R"({"error": "internal"})")));
  EXPECT_FALSE(IsPermissionRecorded(Json(R"("ok")")));
}

}  // namespace
}  // namespace rag_ingestion
