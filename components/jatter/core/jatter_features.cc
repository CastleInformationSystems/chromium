// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/jatter/core/jatter_features.h"

namespace jatter {

BASE_FEATURE(kJatterOmniboxAskRow, base::FEATURE_ENABLED_BY_DEFAULT);

BASE_FEATURE_PARAM(bool,
                   kJatterOmniboxAskRowKeyword,
                   &kJatterOmniboxAskRow,
                   "keyword_enabled",
                   true);

BASE_FEATURE(kJatterHideEnterpriseCorePromotion,
             base::FEATURE_ENABLED_BY_DEFAULT);

BASE_FEATURE(kJatterHideDockingPromo, base::FEATURE_ENABLED_BY_DEFAULT);

bool IsOmniboxAskRowEnabled() {
  return base::FeatureList::IsEnabled(kJatterOmniboxAskRow);
}

bool IsOmniboxKeywordEnabled() {
  return IsOmniboxAskRowEnabled() && kJatterOmniboxAskRowKeyword.Get();
}

}  // namespace jatter
