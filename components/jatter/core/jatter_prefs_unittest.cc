// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/jatter/core/jatter_prefs.h"

#include "components/jatter/core/jatter_pref_names.h"
#include "components/prefs/testing_pref_service.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace jatter {
namespace {

class JatterPrefsTest : public testing::Test {
 protected:
  void SetUp() override { RegisterProfilePrefs(pref_service_.registry()); }

  TestingPrefServiceSimple pref_service_;
};

TEST_F(JatterPrefsTest, DefaultsToAuto) {
  EXPECT_EQ(GetOmniboxEnterDefault(&pref_service_), OmniboxEnterDefault::kAuto);
  EXPECT_EQ(pref_service_.GetInteger(prefs::kJatterOmniboxEnterDefault), 0);
}

TEST_F(JatterPrefsTest, ReadsEachValue) {
  for (OmniboxEnterDefault value :
       {OmniboxEnterDefault::kAuto, OmniboxEnterDefault::kSearch,
        OmniboxEnterDefault::kJatter}) {
    pref_service_.SetInteger(prefs::kJatterOmniboxEnterDefault,
                             static_cast<int>(value));
    EXPECT_EQ(GetOmniboxEnterDefault(&pref_service_), value);
  }
}

// Android writes the values from its own list; settings written by a newer
// build must not break an older one.
TEST_F(JatterPrefsTest, UnknownValuesMeanAuto) {
  for (int value : {-1, 3, 99}) {
    SCOPED_TRACE(value);
    pref_service_.SetInteger(prefs::kJatterOmniboxEnterDefault, value);
    EXPECT_EQ(GetOmniboxEnterDefault(&pref_service_),
              OmniboxEnterDefault::kAuto);
  }
}

TEST(JatterPrefsWithoutRegistrationTest, MeansAuto) {
  TestingPrefServiceSimple unregistered;
  EXPECT_EQ(GetOmniboxEnterDefault(&unregistered), OmniboxEnterDefault::kAuto);
  EXPECT_EQ(GetOmniboxEnterDefault(nullptr), OmniboxEnterDefault::kAuto);
}

}  // namespace
}  // namespace jatter
