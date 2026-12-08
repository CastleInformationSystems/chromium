// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// JATTER(omnibox-ask): the "Pressing Enter in the address bar" setting on
// chrome://settings/ai. Runs against the profile's real preferences, so it
// also checks that the pref is registered and allowlisted.

import 'chrome://settings/settings.js';

import type {SettingsCollapseRadioButtonElement, SettingsRadioGroupElement} from 'chrome://settings/lazy_load.js';
import type {SettingsAiPageElement} from 'chrome://settings/settings.js';
import {loadTimeData, PrefService, Router, routes} from 'chrome://settings/settings.js';
import {assertEquals, assertFalse, assertTrue} from 'chrome://webui-test/chai_assert.js';
import {flushTasks} from 'chrome://webui-test/polymer_test_util.js';
import {isVisible, microtasksFinished} from 'chrome://webui-test/test_util.js';

const PREF_NAME = 'jatter.omnibox.enter_default';

suite('JatterAiPage', function() {
  let page: SettingsAiPageElement;
  let prefService: PrefService;

  suiteSetup(function() {
    loadTimeData.overrideValues({
      showAiPage: true,
      showAiPageAiFeatureSection: true,
    });
  });

  setup(async function() {
    // The real PrefsBrowserProxy (chrome.settingsPrivate), so the page reads
    // and saves the profile's preferences.
    PrefService.resetInstanceForTesting();
    prefService = PrefService.getInstance();
    await prefService.whenInitialized();
  });

  teardown(function() {
    Router.getInstance().resetRouteForTesting();
  });

  async function createPage(showSetting: boolean) {
    // Read when the page is created, so set it first.
    loadTimeData.overrideValues({showJatterOmniboxEnterDefault: showSetting});
    document.body.innerHTML = window.trustedTypes!.emptyHTML;
    page = document.createElement('settings-ai-page');
    Router.getInstance().navigateTo(routes.AI);
    document.body.appendChild(page);
    await microtasksFinished();
  }

  function option(id: string): SettingsCollapseRadioButtonElement {
    const element =
        page.shadowRoot!.querySelector<SettingsCollapseRadioButtonElement>(
            `#${id}`);
    assertTrue(!!element, id);
    return element;
  }

  // The value in the profile, not just in the page's copy of the prefs.
  async function persistedValue(): Promise<number> {
    const pref = await chrome.settingsPrivate.getPref(PREF_NAME);
    return pref.value as number;
  }

  test('HiddenWithoutAskJatter', async () => {
    await createPage(false);
    assertFalse(!!page.shadowRoot!.querySelector('#jatterOmniboxEnterDefault'));
    assertFalse(
        !!page.shadowRoot!.querySelector('#jatterOmniboxEnterDefaultGroup'));
  });

  test('ShowsThreeOptionsWithAutomaticByDefault', async () => {
    await createPage(true);
    const group =
        page.shadowRoot!.querySelector<SettingsRadioGroupElement>(
            '#jatterOmniboxEnterDefaultGroup');
    assertTrue(!!group);
    assertTrue(isVisible(group));
    assertEquals(
        loadTimeData.getString('jatterOmniboxEnterDefaultTitle'),
        group.groupAriaLabel);

    assertEquals(0, prefService.getPref<number>(PREF_NAME).value);
    assertEquals('0', group.selected);
    assertTrue(option('jatterOmniboxEnterDefaultAuto').checked);
    assertEquals(
        loadTimeData.getString('jatterOmniboxEnterDefaultAuto'),
        option('jatterOmniboxEnterDefaultAuto').label);
    assertEquals(
        loadTimeData.getString('jatterOmniboxEnterDefaultSearchDescription'),
        option('jatterOmniboxEnterDefaultSearch').subLabel);
    assertFalse(option('jatterOmniboxEnterDefaultSearch').checked);
    assertFalse(option('jatterOmniboxEnterDefaultJatter').checked);
  });

  test('ChoosingAnOptionSavesIt', async () => {
    await createPage(true);

    option('jatterOmniboxEnterDefaultJatter').click();
    await flushTasks();
    assertEquals(2, prefService.getPref<number>(PREF_NAME).value);
    assertEquals(2, await persistedValue());

    option('jatterOmniboxEnterDefaultSearch').click();
    await flushTasks();
    assertEquals(1, prefService.getPref<number>(PREF_NAME).value);
    assertEquals(1, await persistedValue());

    option('jatterOmniboxEnterDefaultAuto').click();
    await flushTasks();
    assertEquals(0, await persistedValue());
  });
});
