// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef IOS_CHROME_BROWSER_AIM_MODEL_IOS_CHROME_AIM_ELIGIBILITY_SERVICE_H_
#define IOS_CHROME_BROWSER_AIM_MODEL_IOS_CHROME_AIM_ELIGIBILITY_SERVICE_H_

#include <string>

#include "components/keyed_service/core/keyed_service.h"
#include "components/omnibox/browser/aim_eligibility_service.h"

class PrefService;
class TemplateURLService;

namespace variations {
class VariationsService;
}

namespace network {
class SharedURLLoaderFactory;
}

// Implements the AimEligibilityService on iOS, utilizing the platform's native
// country and locale detection to determine eligibility for AI mode features.
class IOSChromeAimEligibilityService : public AimEligibilityService {
 public:
  IOSChromeAimEligibilityService(
      PrefService* pref_service,
      TemplateURLService* template_url_service,
      scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
      signin::IdentityManager* identity_manager,
      Configuration configuration);
  ~IOSChromeAimEligibilityService() override;

  // AimEligibilityService:
  // JATTER(omnibox-ask): false while Ask Jatter is on, which hides every AI
  // Mode entry point (the composebox's AI Mode, its tools and "+" menu, the
  // app bar button, the NTP button and tile, AI Mode suggestions) as for users
  // Google says aren't eligible. The composebox stays a plain omnibox, where
  // the Ask Jatter row shows.
  bool IsAimAllowedByFeatureAndPolicy() const override;
  std::string GetLocaleImpl() const override;
  variations::VariationsService* GetVariationsService() const override;
};

#endif  // IOS_CHROME_BROWSER_AIM_MODEL_IOS_CHROME_AIM_ELIGIBILITY_SERVICE_H_
