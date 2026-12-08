// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_JATTER_CORE_JATTER_PREF_NAMES_H_
#define COMPONENTS_JATTER_CORE_JATTER_PREF_NAMES_H_

// Names of the Jatter profile preferences that live in //components. Java
// reads them as org.chromium.chrome.browser.preferences.Pref constants, which
// //chrome/browser/preferences generates from this file. Register them with
// jatter::RegisterProfilePrefs() (jatter_prefs.h).

namespace jatter::prefs {

// An integer pref: what Enter opens when the omnibox shows the Ask Jatter row,
// as set by the "Pressing Enter in the address bar" setting. A
// jatter::OmniboxEnterDefault value. Not synced.
inline constexpr char kJatterOmniboxEnterDefault[] =
    "jatter.omnibox.enter_default";

}  // namespace jatter::prefs

#endif  // COMPONENTS_JATTER_CORE_JATTER_PREF_NAMES_H_
