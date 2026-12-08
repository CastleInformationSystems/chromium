// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// The @jatter starter pack engine's data, and how existing profiles get it.

#include <memory>
#include <vector>

#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_service.h"
#include "components/search_engines/template_url_starter_pack_data.h"
#include "components/search_engines/util.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {

using StarterPackId = template_url_starter_pack_data::StarterPackId;

constexpr int kJatterId = static_cast<int>(StarterPackId::kJatter);

// Upstream's starter pack data version when @jatter was added.
constexpr int kUpstreamDataVersion = 13;

TEST(JatterStarterPackTest, DataVersionIsAboveUpstreams) {
  // Starter pack data merges into a profile only when this version goes up. A
  // rebase that takes upstream's value would leave @jatter out of profiles
  // created before it.
  EXPECT_GT(template_url_starter_pack_data::GetDataVersion(),
            kUpstreamDataVersion);
}

TEST(JatterStarterPackTest, IdIsUnique) {
  int count = 0;
  for (const auto& data : template_url_starter_pack_data::GetStarterPackEngines()) {
    count += data->starter_pack_id == kJatterId;
    EXPECT_LT(data->starter_pack_id,
              static_cast<int>(StarterPackId::kMaxStarterPackId));
  }
  EXPECT_EQ(count, 1);
}

TEST(JatterStarterPackTest, ExistingProfilesGetJatterOnUpgrade) {
  // A profile from before @jatter: upstream's engines, nothing else.
  TemplateURLService::OwnedTemplateURLVector existing;
  for (const auto& data : template_url_starter_pack_data::GetStarterPackEngines()) {
    if (data->starter_pack_id != kJatterId) {
      existing.push_back(std::make_unique<TemplateURL>(*data));
    }
  }

  std::vector<std::unique_ptr<TemplateURLData>> current =
      template_url_starter_pack_data::GetStarterPackEngines();
  const ActionsFromCurrentData actions =
      CreateActionsFromCurrentStarterPackData(&current, existing,
                                              TemplateURLMergeOption::kDefault);

  ASSERT_EQ(actions.added_engines.size(), 1u);
  EXPECT_EQ(actions.added_engines[0].starter_pack_id, kJatterId);
  EXPECT_EQ(actions.added_engines[0].keyword(), u"@jatter");
  EXPECT_EQ(actions.edited_engines.size(), existing.size());
  EXPECT_TRUE(actions.removed_engines.empty());
}

}  // namespace
