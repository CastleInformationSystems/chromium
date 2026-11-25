// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef IOS_CHROME_BROWSER_JATTER_JATTER_FIREBASE_CLIENT_FACTORY_H_
#define IOS_CHROME_BROWSER_JATTER_JATTER_FIREBASE_CLIENT_FACTORY_H_

#include "base/no_destructor.h"
#include "ios/chrome/browser/shared/model/profile/profile_keyed_service_factory_ios.h"

class JatterFirebaseClient;
class ProfileIOS;

class JatterFirebaseClientFactory : public ProfileKeyedServiceFactoryIOS {
 public:
  static JatterFirebaseClient* GetForProfile(ProfileIOS* profile);
  static JatterFirebaseClientFactory* GetInstance();

  JatterFirebaseClientFactory(const JatterFirebaseClientFactory&) = delete;
  JatterFirebaseClientFactory& operator=(const JatterFirebaseClientFactory&) = delete;

 private:
  friend class base::NoDestructor<JatterFirebaseClientFactory>;

  JatterFirebaseClientFactory();
  ~JatterFirebaseClientFactory() override;

  // ProfileKeyedServiceFactoryIOS implementation.
  std::unique_ptr<KeyedService> BuildServiceInstanceFor(
      ProfileIOS* profile) const override;
  void RegisterProfilePrefs(
      user_prefs::PrefRegistrySyncable* registry) override;
};

#endif  // IOS_CHROME_BROWSER_JATTER_JATTER_FIREBASE_CLIENT_FACTORY_H_