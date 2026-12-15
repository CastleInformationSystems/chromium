// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

package org.chromium.chrome.browser.safe_browsing.settings;

import android.os.Bundle;

import androidx.annotation.VisibleForTesting;

import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;

/** Fragment containing enhanced protection settings. */
@NullMarked
public class EnhancedProtectionSettingsFragment extends SafeBrowsingSettingsFragmentBase {
    @VisibleForTesting static final String PREF_LEARN_MORE = "learn_more";

    @Override
    protected int getPreferenceResource() {
        return R.xml.enhanced_protection_preferences;
    }

    @Override
    protected void onCreatePreferencesInternal(@Nullable Bundle bundle, @Nullable String s) {
        // findPreference(PREF_LEARN_MORE)
        //         .setSummary(
        //                 SpanApplier.applySpans(
        //                         getResources()
        //                                 .getString(
        //                                         R.string
        //                                                 .safe_browsing_enhanced_protection_learn_more_label),
        //                         new SpanApplier.SpanInfo(
        //                                 "<link>",
        //                                 "</link>",
        //                                 new ChromeClickableSpan(
        //                                         getContext(), this::onLearnMoreClicked))));
    }

    @Override
    public @AnimationType int getAnimationType() {
        return AnimationType.PROPERTY;
    }
}
