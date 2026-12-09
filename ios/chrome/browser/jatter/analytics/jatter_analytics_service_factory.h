// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef IOS_CHROME_BROWSER_JATTER_ANALYTICS_JATTER_ANALYTICS_SERVICE_FACTORY_H_
#define IOS_CHROME_BROWSER_JATTER_ANALYTICS_JATTER_ANALYTICS_SERVICE_FACTORY_H_

#include "ios/chrome/browser/jatter/analytics/jatter_analytics_service.h"
#include "ios/chrome/browser/shared/model/profile/typed_profile_keyed_service_factory_ios.h"

class ProfileIOS;

class JatterAnalyticsServiceFactory final
    : public TypedProfileKeyedServiceFactoryIOS<JatterAnalyticsServiceFactory,
                                                JatterAnalyticsService> {
 public:
  explicit JatterAnalyticsServiceFactory(PassKey key);

 private:
  // ProfileKeyedServiceFactoryIOS implementation.
  std::unique_ptr<KeyedService> BuildServiceInstanceFor(
      ProfileIOS& profile) const final;
  void RegisterProfilePrefs(
      user_prefs::PrefRegistrySyncable* registry) override;
};

#endif  // IOS_CHROME_BROWSER_JATTER_ANALYTICS_JATTER_ANALYTICS_SERVICE_FACTORY_H_