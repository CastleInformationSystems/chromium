package org.chromium.chrome.browser.settings;

import android.os.Bundle;
import android.text.SpannableString;
import android.text.Spanned;
import android.text.style.TextAppearanceSpan;

import androidx.annotation.StringRes;
import androidx.annotation.VisibleForTesting;
import androidx.preference.ListPreference;
import androidx.preference.PreferenceFragmentCompat;

import org.chromium.chrome.R;
import org.chromium.chrome.browser.firstrun.JatterFreJniJni;
import org.chromium.chrome.browser.flags.ChromeFeatureList;
import org.chromium.chrome.browser.preferences.Pref;
import org.chromium.chrome.browser.profiles.Profile;
import org.chromium.chrome.browser.profiles.ProfileManager;
import org.chromium.components.browser_ui.settings.ChromeSwitchPreference;
import org.chromium.components.prefs.PrefService;
import org.chromium.components.user_prefs.UserPrefs;

public class JatterAiPreferenceFragment extends PreferenceFragmentCompat {
    // JATTER(omnibox-ask): "Pressing Enter in the address bar".
    @VisibleForTesting
    static final String PREF_OMNIBOX_ENTER_DEFAULT = "jatter_omnibox_enter_default";

    @Override
    public void onCreatePreferences(Bundle savedInstanceState, String rootKey) {
        // Inflate the XML layout
        setPreferencesFromResource(R.xml.jatter_ai_preferences, rootKey);
        getActivity().setTitle("Jatter AI");

        Profile profile = ProfileManager.getLastUsedRegularProfile();
        ChromeSwitchPreference personalizationToggle = findPreference("jatter_always_allow_personalization");

        if (personalizationToggle != null && profile != null) {
            // Set initial state from C++
            boolean isEnabled = JatterFreJniJni.get().getAlwaysAllowPersonalization(profile);
            personalizationToggle.setChecked(isEnabled);

            // Listen for user toggles and send back to C++
            personalizationToggle.setOnPreferenceChangeListener((preference, newValue) -> {
                boolean isChecked = (boolean) newValue;
                JatterFreJniJni.get().setAlwaysAllowPersonalization(profile, isChecked);
                return true;
            });
        }

        setUpOmniboxEnterDefault(profile);
    }

    // --- JATTER(omnibox-ask) ---
    /**
     * Shows "Pressing Enter in the address bar" while Ask Jatter is in the omnibox. Its values
     * are jatter::OmniboxEnterDefault (components/jatter/core/jatter_prefs.h): 0 automatic, 1
     * search, 2 Ask Jatter. Incognito profiles read the same pref.
     */
    private void setUpOmniboxEnterDefault(Profile profile) {
        ListPreference enterDefault = findPreference(PREF_OMNIBOX_ENTER_DEFAULT);
        if (enterDefault == null
                || profile == null
                || !ChromeFeatureList.sJatterOmniboxAskRow.isEnabled()) {
            return;
        }

        final CharSequence[] labels = {
            getString(R.string.jatter_omnibox_enter_default_auto),
            getString(R.string.jatter_omnibox_enter_default_search),
            getString(R.string.jatter_omnibox_enter_default_jatter),
        };
        // In the dialog each option shows its description under its name.
        enterDefault.setEntries(
                new CharSequence[] {
                    option(labels[0], R.string.jatter_omnibox_enter_default_auto_description),
                    option(labels[1], R.string.jatter_omnibox_enter_default_search_description),
                    option(labels[2], R.string.jatter_omnibox_enter_default_jatter_description),
                });
        enterDefault.setEntryValues(new CharSequence[] {"0", "1", "2"});

        PrefService prefs = UserPrefs.get(profile);
        int value = prefs.getInteger(Pref.JATTER_OMNIBOX_ENTER_DEFAULT);
        if (value < 0 || value >= labels.length) {
            value = 0; // A value from a newer build: treat it as automatic, as native does.
        }
        enterDefault.setValue(String.valueOf(value));
        enterDefault.setSummaryProvider(
                preference -> {
                    ListPreference list = (ListPreference) preference;
                    return labels[Math.max(list.findIndexOfValue(list.getValue()), 0)];
                });
        enterDefault.setOnPreferenceChangeListener(
                (preference, newValue) -> {
                    prefs.setInteger(
                            Pref.JATTER_OMNIBOX_ENTER_DEFAULT,
                            Integer.parseInt((String) newValue));
                    return true;
                });
        enterDefault.setVisible(true);
    }

    private CharSequence option(CharSequence label, @StringRes int descriptionId) {
        String description = getString(descriptionId);
        SpannableString text = new SpannableString(label + "\n" + description);
        TextAppearanceSpan secondary =
                new TextAppearanceSpan(
                        requireContext(), R.style.TextAppearance_TextMedium_Secondary);
        text.setSpan(
                secondary,
                label.length() + 1,
                text.length(),
                Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        return text;
    }

    // --- JATTER END ---
}
