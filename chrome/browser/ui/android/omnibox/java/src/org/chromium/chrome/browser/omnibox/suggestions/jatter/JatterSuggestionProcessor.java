// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

package org.chromium.chrome.browser.omnibox.suggestions.jatter;

import org.chromium.build.annotations.NullMarked;
import org.chromium.chrome.browser.omnibox.R;
import org.chromium.chrome.browser.omnibox.styles.OmniboxDrawableState;
import org.chromium.chrome.browser.omnibox.suggestions.AutocompleteUIContext;
import org.chromium.chrome.browser.omnibox.suggestions.basic.BasicSuggestionProcessor;
import org.chromium.components.omnibox.AutocompleteMatch;

/**
 * JATTER(omnibox-ask): the "Ask Jatter" row. Laid out like a search row: the typed text, then "Ask
 * Jatter" (the match's description) on the second line, with Jatter's icon in its own colors. The
 * row has no refine arrow; see {@link AutocompleteMatch#isRefineable()}.
 */
@NullMarked
public class JatterSuggestionProcessor extends BasicSuggestionProcessor {
    /**
     * @param uiContext Context object containing common UI dependencies.
     */
    public JatterSuggestionProcessor(AutocompleteUIContext uiContext) {
        super(uiContext);
    }

    @Override
    public boolean doesProcessSuggestion(AutocompleteMatch suggestion, int position) {
        return suggestion.isJatterAsk();
    }

    @Override
    protected OmniboxDrawableState getFallbackIcon(AutocompleteMatch suggestion) {
        // 159: forSmallIcon() takes the OmniboxResourceProvider instead of a Context.
        return OmniboxDrawableState.forSmallIcon(
                mUiContext.resourceProvider,
                R.drawable.ic_jatter_omnibox_24dp,
                /* allowTint= */ false);
    }
}
