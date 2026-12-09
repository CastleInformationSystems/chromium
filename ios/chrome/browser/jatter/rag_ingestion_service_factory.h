// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_SERVICE_FACTORY_H_
#define IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_SERVICE_FACTORY_H_

#include "ios/chrome/browser/jatter/rag_ingestion_service.h"
#include "ios/chrome/browser/shared/model/profile/typed_profile_keyed_service_factory_ios.h"

namespace user_prefs {
class PrefRegistrySyncable;
}

class ProfileIOS;

// Singleton that owns all RagIngestionServices and associates them with
// ProfileIOS.
class RagIngestionServiceFactory final
    : public TypedProfileKeyedServiceFactoryIOS<RagIngestionServiceFactory,
                                                RagIngestionService> {
 public:
  explicit RagIngestionServiceFactory(PassKey key);

 private:
  // ProfileKeyedServiceFactoryIOS implementation.
  std::unique_ptr<KeyedService> BuildServiceInstanceFor(
      ProfileIOS& profile) const final;
  void RegisterProfilePrefs(
      user_prefs::PrefRegistrySyncable* registry) override;
};

#endif  // IOS_CHROME_BROWSER_JATTER_RAG_INGESTION_SERVICE_FACTORY_H_