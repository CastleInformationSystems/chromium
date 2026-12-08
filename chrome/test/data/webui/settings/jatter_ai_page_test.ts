// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// JATTER(omnibox-ask): the "Pressing Enter in the address bar" setting on
// chrome://settings/ai. Runs against the profile's real preferences, so it
// also checks that the pref is registered and allowlisted.

import 'chrome://settings/settings.js';

import type {SettingsCollapseRadioButtonElement, SettingsRadioGroupElement} from 'chrome://settings/lazy_load.js';
import type {SettingsAiPageElement, SettingsPrefsElement} from 'chrome://settings/settings.js';
import {CrSettingsPrefs, loadTimeData, Router, routes} from 'chrome://settings/settings.js';
import {assertEquals, assertFalse, assertTrue} from 'chrome://webui-test/chai_assert.js';
import {flushTasks} from 'chrome://webui-test/polymer_test_util.js';
import {isVisible} from 'chrome://webui-test/test_util.js';

const PREF_NAME = 'jatter.omnibox.enter_default';

suite('JatterAiPage', function() {
  let page: SettingsAiPageElement;
  let settingsPrefs: SettingsPrefsElement;

  suiteSetup(function() {
    loadTimeData.overrideValues({
      showAiPage: true,
      showAiPageAiFeatureSection: true,
    });
  });

  teardown(function() {
    Router.getInstance().resetRouteForTesting();
  });

  async function createPage(showSetting: boolean) {
    loadTimeData.overrideValues({showJatterOmniboxEnterDefault: showSetting});
    document.body.innerHTML = window.trustedTypes!.emptyHTML;
    // A new, connected settings-prefs for each page (as in AiPageIndex): it
    // only saves changes while connected, and disconnecting resets it.
    settingsPrefs = document.createElement('settings-prefs');
    document.body.appendChild(settingsPrefs);
    await CrSettingsPrefs.initialized;
    page = document.createElement('settings-ai-page');
    page.prefs = settingsPrefs.prefs;
    // Pass the page's changes on to settings-prefs, which saves them, as the
    // two-way prefs binding in settings-ui does in the app.
    page.addEventListener('prefs-changed', e => {
      const {path, value} =
          (e as CustomEvent<{path?: string, value: unknown}>).detail;
      if (path) {
        settingsPrefs.notifyPath(path, value);
      }
    });
    Router.getInstance().navigateTo(routes.AI);
    document.body.appendChild(page);
    await flushTasks();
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

    assertEquals(0, page.getPref(PREF_NAME).value);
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
    assertEquals(2, page.getPref(PREF_NAME).value);
    assertEquals(2, await persistedValue());

    option('jatterOmniboxEnterDefaultSearch').click();
    await flushTasks();
    assertEquals(1, page.getPref(PREF_NAME).value);
    assertEquals(1, await persistedValue());

    option('jatterOmniboxEnterDefaultAuto').click();
    await flushTasks();
    assertEquals(0, await persistedValue());
  });
});
