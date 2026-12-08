// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_JATTER_CORE_JATTER_PREFS_H_
#define COMPONENTS_JATTER_CORE_JATTER_PREFS_H_

class PrefRegistrySimple;
class PrefService;

namespace jatter {

// What Enter opens when the omnibox shows the Ask Jatter row: the "Pressing
// Enter in the address bar" setting, kept in prefs::kJatterOmniboxEnterDefault.
// The values are persisted and Android's settings list them, so don't
// renumber.
enum class OmniboxEnterDefault {
  // The on-device classifier decides: Ask Jatter for questions and tasks,
  // search for everything else.
  kAuto = 0,
  // Search. Ask Jatter is the row just below the search row.
  kSearch = 1,
  // Ask Jatter, the row just above the search row, except where the omnibox's
  // hard rules keep another default: inline autocompletion, a typed URL, and
  // keyword mode.
  kJatter = 2,
  kMaxValue = kJatter,
};

// Registers the Jatter profile preferences that live in //components.
void RegisterProfilePrefs(PrefRegistrySimple* registry);

// The setting in `pref_service`. kAuto if `pref_service` is null, if the pref
// isn't registered there (embedders and tests that don't use it), or if it
// holds a value this build doesn't know.
OmniboxEnterDefault GetOmniboxEnterDefault(const PrefService* pref_service);

}  // namespace jatter

#endif  // COMPONENTS_JATTER_CORE_JATTER_PREFS_H_
