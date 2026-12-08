// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/jatter/core/jatter_prefs.h"

#include "components/jatter/core/jatter_pref_names.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"

namespace jatter {

void RegisterProfilePrefs(PrefRegistrySimple* registry) {
  registry->RegisterIntegerPref(prefs::kJatterOmniboxEnterDefault,
                                static_cast<int>(OmniboxEnterDefault::kAuto));
}

OmniboxEnterDefault GetOmniboxEnterDefault(const PrefService* pref_service) {
  if (!pref_service ||
      !pref_service->FindPreference(prefs::kJatterOmniboxEnterDefault)) {
    return OmniboxEnterDefault::kAuto;
  }
  const int value = pref_service->GetInteger(prefs::kJatterOmniboxEnterDefault);
  if (value < static_cast<int>(OmniboxEnterDefault::kAuto) ||
      value > static_cast<int>(OmniboxEnterDefault::kMaxValue)) {
    return OmniboxEnterDefault::kAuto;
  }
  return static_cast<OmniboxEnterDefault>(value);
}

}  // namespace jatter
