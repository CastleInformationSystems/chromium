// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

package org.chromium.chrome.browser.settings;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;
import static org.mockito.ArgumentMatchers.anyInt;
import static org.mockito.ArgumentMatchers.anyString;
import static org.mockito.Mockito.never;
import static org.mockito.Mockito.verify;
import static org.mockito.Mockito.when;

import android.os.Bundle;

import androidx.fragment.app.testing.FragmentScenario;
import androidx.preference.ListPreference;

import org.junit.After;
import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.mockito.Mock;
import org.mockito.junit.MockitoJUnit;
import org.mockito.junit.MockitoRule;

import org.chromium.base.ContextUtils;
import org.chromium.base.test.BaseRobolectricTestRunner;
import org.chromium.base.test.util.Features.DisableFeatures;
import org.chromium.base.test.util.Features.EnableFeatures;
import org.chromium.chrome.R;
import org.chromium.chrome.browser.firstrun.JatterFreJni;
import org.chromium.chrome.browser.firstrun.JatterFreJniJni;
import org.chromium.chrome.browser.flags.ChromeFeatureList;
import org.chromium.chrome.browser.preferences.Pref;
import org.chromium.chrome.browser.profiles.Profile;
import org.chromium.chrome.browser.profiles.ProfileManager;
import org.chromium.components.prefs.PrefService;
import org.chromium.components.user_prefs.UserPrefs;
import org.chromium.components.user_prefs.UserPrefsJni;

/**
 * JATTER(omnibox-ask): "Pressing Enter in the address bar" in {@link JatterAiPreferenceFragment}.
 */
@RunWith(BaseRobolectricTestRunner.class)
public class JatterAiPreferenceFragmentTest {
    @Rule public MockitoRule mMockitoRule = MockitoJUnit.rule();

    @Mock private Profile mProfile;
    @Mock private PrefService mPrefService;
    @Mock private UserPrefs.Natives mUserPrefsJni;
    @Mock private JatterFreJni.Natives mJatterFreJni;

    private FragmentScenario<JatterAiPreferenceFragment> mScenario;
    private ListPreference mEnterDefault;

    @Before
    public void setUp() {
        ProfileManager.setLastUsedProfileForTesting(mProfile);
        UserPrefsJni.setInstanceForTesting(mUserPrefsJni);
        when(mUserPrefsJni.get(mProfile)).thenReturn(mPrefService);
        JatterFreJniJni.setInstanceForTesting(mJatterFreJni);
    }

    @After
    public void tearDown() {
        if (mScenario != null) {
            mScenario.close();
        }
    }

    private void launch() {
        mScenario =
                FragmentScenario.launchInContainer(
                        JatterAiPreferenceFragment.class,
                        Bundle.EMPTY,
                        R.style.Theme_Chromium_Settings);
        mScenario.onFragment(
                fragment ->
                        mEnterDefault =
                                fragment.findPreference(
                                        JatterAiPreferenceFragment.PREF_OMNIBOX_ENTER_DEFAULT));
    }

    private static String string(int id) {
        return ContextUtils.getApplicationContext().getString(id);
    }

    @Test
    @DisableFeatures(ChromeFeatureList.JATTER_OMNIBOX_ASK_ROW)
    public void hiddenWithoutAskJatter() {
        launch();
        assertFalse(mEnterDefault.isVisible());
        verify(mPrefService, never()).setInteger(anyString(), anyInt());
    }

    @Test
    @EnableFeatures(ChromeFeatureList.JATTER_OMNIBOX_ASK_ROW)
    public void showsTheSavedChoice() {
        when(mPrefService.getInteger(Pref.JATTER_OMNIBOX_ENTER_DEFAULT)).thenReturn(2);
        launch();

        assertTrue(mEnterDefault.isVisible());
        assertEquals("2", mEnterDefault.getValue());
        assertEquals(
                string(R.string.jatter_omnibox_enter_default_jatter),
                mEnterDefault.getSummary().toString());

        // Each option shows its name, then its description.
        CharSequence[] entries = mEnterDefault.getEntries();
        assertEquals(3, entries.length);
        assertEquals(
                string(R.string.jatter_omnibox_enter_default_search)
                        + "\n"
                        + string(R.string.jatter_omnibox_enter_default_search_description),
                entries[1].toString());
    }

    @Test
    @EnableFeatures(ChromeFeatureList.JATTER_OMNIBOX_ASK_ROW)
    public void unknownValuesShowAutomatic() {
        when(mPrefService.getInteger(Pref.JATTER_OMNIBOX_ENTER_DEFAULT)).thenReturn(7);
        launch();
        assertEquals("0", mEnterDefault.getValue());
    }

    @Test
    @EnableFeatures(ChromeFeatureList.JATTER_OMNIBOX_ASK_ROW)
    public void choosingSavesThePref() {
        launch();
        assertTrue(mEnterDefault.callChangeListener("1"));
        verify(mPrefService).setInteger(Pref.JATTER_OMNIBOX_ENTER_DEFAULT, 1);
        assertTrue(mEnterDefault.callChangeListener("2"));
        verify(mPrefService).setInteger(Pref.JATTER_OMNIBOX_ENTER_DEFAULT, 2);
    }
}
