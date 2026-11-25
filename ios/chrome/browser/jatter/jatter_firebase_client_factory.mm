// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "ios/chrome/browser/jatter/jatter_firebase_client_factory.h"

#import "components/keyed_service/ios/browser_state_dependency_manager.h"
#import "ios/chrome/browser/history/model/history_service_factory.h"
#import "ios/chrome/browser/jatter/jatter_firebase_client.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"

// static
JatterFirebaseClient* JatterFirebaseClientFactory::GetForProfile(ProfileIOS* profile) {
  return GetInstance()->GetServiceForProfileAs<JatterFirebaseClient>(profile, /*create=*/true);
}

// static
JatterFirebaseClientFactory* JatterFirebaseClientFactory::GetInstance() {
  static base::NoDestructor<JatterFirebaseClientFactory> instance;
  return instance.get();
}

JatterFirebaseClientFactory::JatterFirebaseClientFactory()
    : ProfileKeyedServiceFactoryIOS("JatterFirebaseClient") {
  DependsOn(ios::HistoryServiceFactory::GetInstance());
}

JatterFirebaseClientFactory::~JatterFirebaseClientFactory() = default;

std::unique_ptr<KeyedService> JatterFirebaseClientFactory::BuildServiceInstanceFor(
    ProfileIOS* profile) const {
  // 1. Build the client
  auto service = std::make_unique<JatterFirebaseClient>();
  
  // 2. Plug it into the History system so it can "park" visits
  service->StartObservingProfile(profile);
  
  // 3. Return the fully wired service
  return service;
}

void JatterFirebaseClientFactory::RegisterProfilePrefs(
    user_prefs::PrefRegistrySyncable* registry) {
  // Empty: Client does not register profile-specific preferences.
}