// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_JATTER_CORE_JATTER_FEATURES_H_
#define COMPONENTS_JATTER_CORE_JATTER_FEATURES_H_

#include "base/feature_list.h"
#include "base/metrics/field_trial_params.h"

namespace jatter {

// The "Ask Jatter" omnibox row, its placement rules and every other entry
// point that sends omnibox text to Jatter. Off: the omnibox behaves as
// upstream's, and the @jatter keyword does nothing.
//
// Jatter builds have no variations server, so this changes only with a new
// build, --enable-features / --disable-features, or chrome://flags.
BASE_DECLARE_FEATURE(kJatterOmniboxAskRow);

// Whether the @jatter keyword works while kJatterOmniboxAskRow is on.
BASE_DECLARE_FEATURE_PARAM(bool, kJatterOmniboxAskRowKeyword);

// Google's "Try Chrome Enterprise Core" promotions: the banners on
// chrome://management and chrome://policy, and the answer to the Chrome Web
// Store's promotion query. On (the default): Jatter never shows them, since
// they offer Google's management product for Chrome (strings decision D8
// section 5). Off: upstream's eligibility check with Google's server decides.
BASE_DECLARE_FEATURE(kJatterHideEnterpriseCorePromotion);

// kJatterOmniboxAskRow is on.
bool IsOmniboxAskRowEnabled();

// kJatterOmniboxAskRow is on and so is its keyword parameter.
bool IsOmniboxKeywordEnabled();

}  // namespace jatter

#endif  // COMPONENTS_JATTER_CORE_JATTER_FEATURES_H_
