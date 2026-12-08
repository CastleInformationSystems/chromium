// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

package org.chromium.chrome.browser.omnibox.suggestions.jatter;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;
import static org.robolectric.Shadows.shadowOf;

import android.view.ContextThemeWrapper;

import androidx.test.filters.SmallTest;

import org.junit.After;
import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.mockito.Mock;
import org.mockito.junit.MockitoJUnit;
import org.mockito.junit.MockitoRule;
import org.robolectric.annotation.Config;

import org.chromium.base.ContextUtils;
import org.chromium.base.supplier.ObservableSuppliers;
import org.chromium.base.test.BaseRobolectricTestRunner;
import org.chromium.chrome.browser.browser_controls.BrowserControlsStateProvider.ControlsPosition;
import org.chromium.chrome.browser.omnibox.R;
import org.chromium.chrome.browser.omnibox.styles.OmniboxDrawableState;
import org.chromium.chrome.browser.omnibox.styles.OmniboxDrawableState.IconSize;
import org.chromium.chrome.browser.omnibox.styles.OmniboxImageSupplier;
import org.chromium.chrome.browser.omnibox.styles.OmniboxResourceProvider;
import org.chromium.chrome.browser.omnibox.suggestions.AutocompleteUIContext;
import org.chromium.chrome.browser.omnibox.suggestions.SuggestionHost;
import org.chromium.chrome.browser.omnibox.suggestions.base.BaseSuggestionViewProperties;
import org.chromium.chrome.browser.omnibox.suggestions.basic.SuggestionViewProperties;
import org.chromium.chrome.browser.share.ShareDelegate;
import org.chromium.chrome.browser.tab.Tab;
import org.chromium.chrome.browser.ui.theme.BrandedColorScheme;
import org.chromium.components.omnibox.AutocompleteInput;
import org.chromium.components.omnibox.AutocompleteMatch;
import org.chromium.components.omnibox.AutocompleteMatchBuilder;
import org.chromium.components.omnibox.OmniboxSuggestionType;
import org.chromium.components.omnibox.action.OmniboxActionDelegate;
import org.chromium.ui.modelutil.PropertyModel;

import java.util.function.Supplier;

/** JATTER(omnibox-ask): tests for {@link JatterSuggestionProcessor}. */
@RunWith(BaseRobolectricTestRunner.class)
@Config(manifest = Config.NONE)
public class JatterSuggestionProcessorUnitTest {
    private static final String TYPED = "why is the sky blue";

    public @Rule MockitoRule mMockitoRule = MockitoJUnit.rule();

    private @Mock SuggestionHost mSuggestionHost;
    private @Mock OmniboxImageSupplier mImageSupplier;
    private @Mock Supplier<Tab> mTabSupplier;
    private @Mock Supplier<ShareDelegate> mShareDelegateSupplier;
    private @Mock OmniboxActionDelegate mActionDelegate;

    private JatterSuggestionProcessor mProcessor;
    private AutocompleteInput mInput;

    @Before
    public void setUp() {
        // TODO(jatter-m159): 159 changed AutocompleteUIContext (resource provider and action
        // delegate) and dropped OmniboxResourceProvider's cache toggles; this follows 159's
        // BasicSuggestionProcessorUnitTest. Confirm on an Android host.
        var context =
                new ContextThemeWrapper(
                        ContextUtils.getApplicationContext(), R.style.Theme_BrowserUI_DayNight);
        AutocompleteUIContext uiContext =
                new AutocompleteUIContext(
                        context,
                        new OmniboxResourceProvider(context, BrandedColorScheme.APP_DEFAULT),
                        mSuggestionHost,
                        null,
                        mImageSupplier,
                        url -> false,
                        mTabSupplier,
                        mShareDelegateSupplier,
                        ObservableSuppliers.createNonNull(ControlsPosition.TOP),
                        mActionDelegate);
        mProcessor = new JatterSuggestionProcessor(uiContext);
        mInput = new AutocompleteInput();
    }

    @After
    public void tearDown() {
        mInput.reset();
    }

    /** A row like the one JatterProvider makes, before or after native marks it Ask Jatter. */
    private static AutocompleteMatch otherEngineMatch(String description, boolean isJatterAsk) {
        return AutocompleteMatchBuilder.searchWithType(OmniboxSuggestionType.SEARCH_OTHER_ENGINE)
                .setDisplayText(TYPED)
                .setFillIntoEdit(TYPED)
                .setDescription(description)
                .setIsJatterAsk(isJatterAsk)
                .build();
    }

    private PropertyModel populate(AutocompleteMatch match) {
        PropertyModel model = mProcessor.createModel();
        mProcessor.populateModel(mInput, match, model, 0);
        return model;
    }

    @Test
    @SmallTest
    public void processesOnlyTheAskJatterRow() {
        assertTrue(mProcessor.doesProcessSuggestion(otherEngineMatch("Ask Jatter", true), 0));

        // Other engines' rows, and Jatter-looking rows native didn't mark, stay with the basic
        // processor.
        assertFalse(mProcessor.doesProcessSuggestion(otherEngineMatch("Ask Jatter", false), 0));
        assertFalse(mProcessor.doesProcessSuggestion(otherEngineMatch("Ask Gemini", false), 0));
        assertFalse(
                mProcessor.doesProcessSuggestion(
                        AutocompleteMatchBuilder.searchWithType(
                                        OmniboxSuggestionType.SEARCH_WHAT_YOU_TYPED)
                                .setDisplayText(TYPED)
                                .build(),
                        0));
    }

    @Test
    @SmallTest
    public void showsTheTypedTextThenAskJatter() {
        PropertyModel model = populate(otherEngineMatch("Ask Jatter", true));

        assertEquals(TYPED, model.get(SuggestionViewProperties.TEXT_LINE_1_TEXT).toString());
        assertEquals("Ask Jatter", model.get(SuggestionViewProperties.TEXT_LINE_2_TEXT).toString());
        assertTrue(model.get(SuggestionViewProperties.IS_SEARCH_SUGGESTION));
    }

    @Test
    @SmallTest
    public void usesTheJatterIconInItsOwnColors() {
        OmniboxDrawableState icon =
                populate(otherEngineMatch("Ask Jatter", true))
                        .get(BaseSuggestionViewProperties.ICON);

        assertEquals(
                R.drawable.ic_jatter_omnibox_24dp, shadowOf(icon.drawable).getCreatedFromResId());
        assertFalse(icon.allowTint);
        assertEquals(IconSize.SMALL, icon.size);
    }

    @Test
    @SmallTest
    public void hasNoRefineArrow() {
        AutocompleteMatch askJatter = otherEngineMatch("Ask Jatter", true);
        assertFalse(askJatter.isRefineable());
        assertNull(populate(askJatter).get(BaseSuggestionViewProperties.ACTION_BUTTONS));

        // Only the Ask Jatter mark takes the arrow away.
        assertTrue(otherEngineMatch("Ask Gemini", false).isRefineable());
    }
}
