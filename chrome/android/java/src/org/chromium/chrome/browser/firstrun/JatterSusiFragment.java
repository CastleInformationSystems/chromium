package org.chromium.chrome.browser.firstrun;

import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.fragment.app.Fragment;

import org.chromium.chrome.R;
import org.chromium.chrome.browser.profiles.Profile;
import org.chromium.chrome.browser.profiles.ProfileManager;
import org.chromium.chrome.browser.content.WebContentsFactory;
import org.chromium.components.embedder_support.delegate.WebContentsDelegateAndroid;
import org.chromium.components.embedder_support.view.ContentView;
import org.chromium.components.thinwebview.ThinWebView;
import org.chromium.components.thinwebview.ThinWebViewAttachParams;
import org.chromium.components.thinwebview.ThinWebViewConstraints;
import org.chromium.components.thinwebview.ThinWebViewFactory;
import org.chromium.content_public.browser.LoadUrlParams;
import org.chromium.content_public.browser.NavigationHandle;
import org.chromium.content_public.browser.WebContents;
import org.chromium.content_public.browser.WebContentsObserver;
import org.chromium.ui.base.ViewAndroidDelegate;
import org.chromium.ui.base.WindowAndroid;
import org.chromium.url.GURL;

/**
 * Step 2 of the Jatter FRE.
 * Shows a native prompt. If accepted, hosts a native Chromium WebContents 
 * to load the web-based authentication flow.
 */
public class JatterSusiFragment extends Fragment implements FirstRunFragment {
    private LinearLayout mPromptLayout;
    private FrameLayout mWebContainer;
    
    private ContentView mContentView;
    private ThinWebView mThinWebView;
    private WebContents mWebContents;
    private WebContentsObserver mWebContentsObserver;

    @Override
    public View onCreateView(
            LayoutInflater inflater, ViewGroup container, Bundle savedInstanceState) {
        return inflater.inflate(R.layout.jatter_susi_fragment, container, false);
    }

    @Override
    public void onViewCreated(@NonNull View view, @Nullable Bundle savedInstanceState) {
        super.onViewCreated(view, savedInstanceState);
        
        mPromptLayout = view.findViewById(R.id.susi_prompt_layout);
        mWebContainer = view.findViewById(R.id.susi_web_container);

        view.findViewById(R.id.susi_skip_button).setOnClickListener(v -> {
            getPageDelegate().advanceToNextPage();
        });

        view.findViewById(R.id.susi_sign_in_button).setOnClickListener(v -> {
            // Hide prompt, show white web background
            mPromptLayout.setVisibility(View.GONE);
            mWebContainer.setVisibility(View.VISIBLE);
            
            startWebAuthFlow();
        });
    }

    private void startWebAuthFlow() {
        Profile profile = ProfileManager.getLastUsedRegularProfile();

        String appUrl = JatterFreJniJni.get().getAppUrl();
        String baseUrl = appUrl.endsWith("/")
                ? appUrl.substring(0, appUrl.length() - 1)
                : appUrl;
        String appHost = new GURL(baseUrl).getHost();

        mWebContents = WebContentsFactory.createWebContents(
                profile, /* initiallyHidden= */ false, /* initializeRenderer= */ true);
        mContentView = ContentView.createContentView(getContext(), mWebContents);

        FirstRunActivity activity = (FirstRunActivity) getActivity();
        WindowAndroid window = activity != null ? activity.getWindowAndroid() : null;

        mWebContents.setDelegates(
                "",
                ViewAndroidDelegate.createBasicDelegate(mContentView),
                mContentView,
                window,
                WebContents.createDefaultInternalsHolder()
        );

        // 159 added enablePermissionRequests to this overload; M147's had no permission support.
        mThinWebView = ThinWebViewFactory.create(
                getContext(),
                new ThinWebViewConstraints(),
                window != null ? window.getIntentRequestTracker() : null,
                /* enablePermissionRequests= */ false
        );

        // 159: attachWebContents() takes ThinWebViewAttachParams instead of the delegate.
        mThinWebView.attachWebContents(
                mWebContents,
                mContentView,
                new ThinWebViewAttachParams.Builder()
                        .setWebContentsDelegate(new WebContentsDelegateAndroid() {})
                        .build());

        mWebContainer.addView(mThinWebView.getView(), new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));

        mWebContentsObserver = new WebContentsObserver(mWebContents) {
            @Override
            public void didStartNavigationInPrimaryMainFrame(NavigationHandle navigation) {
                GURL url = navigation.getUrl();
                if (url == null) return;

                if (!appHost.isEmpty() && appHost.equals(url.getHost())) {
                    String path = url.getPath();
                    if ("/sign_in/complete".equals(path)) {
                        boolean isSubscriber =
                                android.net.Uri.parse(url.getSpec())
                                        .getBooleanQueryParameter("subscriber", false);
                        mWebContents.stop();
                        new Handler(Looper.getMainLooper()).post(() -> {
                            Profile currentProfile = ProfileManager.getLastUsedRegularProfile();
                            JatterFreJni.setIsPlusSubscriber(currentProfile, isSubscriber);
                            getPageDelegate().advanceToNextPage();
                        });
                    } else if ("/sign_in/cancel".equals(path)) {
                        mWebContents.stop();
                        new Handler(Looper.getMainLooper()).post(() -> {
                            getPageDelegate().advanceToNextPage();
                        });
                    }
                }
            }
        };

        mWebContents.getNavigationController().loadUrl(
                new LoadUrlParams(baseUrl + "/sign_in?fre=true&client=android")
        );
    }

    @Override
    public void onDestroyView() {
        super.onDestroyView();
        if (mWebContentsObserver != null) mWebContentsObserver = null;
        if (mThinWebView != null) {
            mThinWebView.destroy();
            mThinWebView = null;
        }
        if (mWebContents != null) {
            mWebContents.destroy();
            mWebContents = null;
        }
    }
    
    @Override
    public void setInitialA11yFocus() {
        // No-op
    }
}
