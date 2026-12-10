# Jatter M159: strings (decision D8)

The Chromium 159 merge carried M147's rebranded strings forward and added 159's new ones (Phase 1 and 2 of `docs/jatter/chromium-159-merge-plan.md`). M147's rebranding removed "Google" from many messages. Some now name a Google service wrongly ("Jatter Wallet"), some hide where data goes ("Images are sent to to improve descriptions"), and some make false claims ("the same spell checker that's used in Jatter search"). Decision D8 (2026-12-08) set three rules. This document records what was changed under them and lists what is left for a decision.

**Status (2026-12-10):** sections 1 to 3 are applied in every source, `components/autofill_strings.grdp` and `components/password_manager_strings.grdp` included. Section 4 was decided 2026-12-10 and applied: each item's **Decided** line says how. Section 5 lists other branding problems found on the way. Fixed: the "Chrome" left in the autofill and password manager messages, and (2026-12-10) "Chromium" in 10 files Jatter never rebranded. Open: the Android terms-of-service title, literal "Chrome" in 13 other unmanaged files (warning pages, page info, management, two iOS extensions, the omnibox, Android's shared browser strings, the payment files, Gemini in Chrome with its actor, skills and suggestions, shared tab groups, chrome://policy, send tab to self, Android's permission messages, smart tab sharing, Android's tab switcher, iOS tips and five desktop files are done).

## How to read it

- Messages are compared with upstream 159's text, rebranded only for the browser's name (Chromium and Chrome become Jatter). Where M147 removed "Google" or replaced it with "Jatter", that word was put back, and only that word: Jatter's other edits to the same message stay.
- 393 of the 414 changed messages now read exactly like upstream with Jatter as the browser's name.
- Grit keys translations by the English text, so a rebranded message has no translation until it is re-keyed. D9 does that with `tools/jatter/rebrand_strings.py rekey` (done 2026-12-09: 109,406 translations in 809 files). It re-keys a message only where Jatter's English is the rebranding rules applied to upstream's English, which most messages here now are. A message changed by hand (section 4) stays English in other languages. Run `rekey` again after any change made from this document.
- Found and changed with `d8_restore.py` (kept with the merge's scripts, not in the repository). A `.grd` message can exist once per platform or brand; each copy counts once.

## 1. "may personalize Search…" without its subject (done)

M147 removed "Google" from "Google may personalize Search and other services based on your history." in sync promos, which left "…in settings. may personalize Search…". Decision D8.1: drop the sentence. 31 messages: 29 in `generated_resources.grd` (recent tabs, history sync and account preview promos) and 2 in `android_chrome_strings.grd`. The 8 messages that still read "Google may personalize…" (iOS, `history_strings.grdp`, `profiles_strings.grdp`) keep it.

## 2. Google's services keep their names (done)

Decision D8.3: Google's services keep their real names, and the browser's own features use Jatter's. M147 had renamed them either way: autofill said "Wallet" and settings said "Jatter Wallet". Each service, with the shortest message as an example:

| Name restored | Messages | Example: now reads | M147 read |
|---|---|---|---|
| Google Account | 143 | Google Account user | Account user |
| Google Wallet | 92 | Google Wallet | Jatter Wallet |
| Google services | 35 | Google Services | Jatter Services |
| Google Lens | 19 | Open Google Lens | Open Lens |
| Google products | 18 | You can use it across Google products | You can use it across products |
| Google Pay | 13 | Google Pay | Jatter Pay |
| Google Drive | 8 | Google Drive | Drive |
| Google Safe Browsing | 7 | This file might be malware.{LINE_BREAK}Google Safe Browsing is checking if this file is unsafe — a scan usually takes a… | This file might be malware.{LINE_BREAK}Safe Browsing is checking if this file is unsafe — a scan usually takes a few se… |
| Google Play | 6 | Go to Google Play | Go to Play |
| Google Calendar | 5 | Don't show Google Calendar | Don't show Calendar |
| Google Translate | 5 | Google Translate | Jatter Translate |
| Google Maps | 4 | {APP_NAME} will open in Jatter. By continuing, you agree to the {BEGIN_LINK1}Google Terms of Service{END_LINK1}, and th… | {APP_NAME} will open in Jatter. By continuing, you agree to the {BEGIN_LINK1}Terms of Service{END_LINK1}, and the {BEGI… |
| Google site | 4 | By turning this off, you can sign in to Google sites like Gmail without signing in to Jatter | By turning this off, you can sign in to sites like Gmail without signing in to Jatter |
| Google Search | 3 | Ask AI Mode in Google Search | Ask AI Mode in Search |
| Google apps | 3 | Temporarily links this data to your Google Account when you're signed in, to protect you across Google apps | Temporarily links this data to your Account when you're signed in, to protect you across Jatter apps |
| Google Workspace | 3 | Consent to connect Google Workspace to Search services | Consent to connect Workspace to Search services |
| Google App | 3 | Go to Google App Home | Go to App Home |
| Google Dashboard | 2 | Sync has been stopped via the Google Dashboard. | Sync has been stopped via the Dashboard. |
| Google activity | 1 | Suggestions based on your {BEGIN_LINK_GOOGLE_ACTIVITY}Google activity{END_LINK_GOOGLE_ACTIVITY} | Suggestions based on your {BEGIN_LINK_GOOGLE_ACTIVITY}activity{END_LINK_GOOGLE_ACTIVITY} |
| Google voices | 1 | Some Google voices may not be available right now | Some voices may not be available right now |
| Google Profile | 1 | Google Profile photo | Jatter Profile photo |

"Google Account" is the largest group. M147 shortened it to "Account", which in Jatter reads as the user's Jatter account. These messages are about sync, Google sign-in, Wallet and Safe Browsing's account-level protection, which all use the Google account.

## 3. Disclosures name Google (done)

Decision D8.2: where data goes to Google's servers, the disclosure says so, in M147's messages and in 159's. In every row below, upstream's text says the data goes to Google (or comes from it, as for spelling suggestions and image descriptions), and the row now says so again. Nine rows (marked by their M147 text) weren't disclosures but false or broken claims about a Google feature, such as "even ones Jatter didn't know about before" for Safe Browsing or "Jatter's strongest account security" for Google's Advanced Protection Program.

Whether each of these features can reach Google from a Jatter build depends on Google API keys, which this repository doesn't set up (no key in the build files). The text describes what the feature does when it works.

| # | Message | Now reads | M147 read |
|---|---|---|---|
| 3.1 | `IDS_ACCOUNT_MANAGEMENT_TITLE` (android_chrome_strings) | Signed in to Google as | Signed in to as |
| 3.2 | `IDS_CLEAR_BROWSING_DATA_MANAGE_OTHER_GOOGLE_DATA_EXPANDABLE_TITLE` (android_chrome_strings) | Manage other Google data | Manage other data |
| 3.3 | `IDS_CONTEXTUAL_SEARCH_PROMO_TITLE` (android_chrome_strings) | Include surrounding text in Google searches? | Include surrounding text in searches? |
| 3.4 | `IDS_CONTEXTUAL_SEARCH_SEE_BETTER_RESULTS_TITLE` (android_chrome_strings) | Include surrounding text in Google searches | Include surrounding text in searches |
| 3.5 | `IDS_CUSTOM_TAB_AMP_PUBLISHER_URL` (android_chrome_strings) | From {PUBLISHER_ORIGIN} – {BEGIN_DEEMPHASIZED}delivered by Google{END_DEEMPHASIZED} | From {PUBLISHER_ORIGIN} – {BEGIN_DEEMPHASIZED}delivered by {END_DEEMPHASIZED} |
| 3.6 | `IDS_IMAGE_DESCRIPTIONS_DIALOG_CONTENT` (android_chrome_strings) | Images are sent to Google to improve descriptions for you. | Images are sent to to improve descriptions for you. |
| 3.7 | `IDS_IMAGE_DESCRIPTIONS_SETTINGS_TOGGLE_CONTENT` (android_chrome_strings) | Some images are sent to Google to improve descriptions for you | Some images are sent to to improve descriptions for you |
| 3.8 | `IDS_LIGHTWEIGHT_FRE_ASSOCIATED_APP_TOS` (android_chrome_strings) | {APP_NAME} will open in Jatter. By continuing, you agree to the {BEGIN_LINK1}Google Terms of Service{END_LINK1}, and the {BEGIN_LINK2}Jatter and ChromeOS Additional Terms of Service{END_LINK2}. | {APP_NAME} will open in Jatter. By continuing, you agree to the {BEGIN_LINK1}Terms of Service{END_LINK1}, and the {BEGIN_LINK2}Jatter and ChromeOS Additional Terms of Service{END_LINK2}. |
| 3.9 | `IDS_LIGHTWEIGHT_FRE_ASSOCIATED_APP_TOS_AND_PRIVACY_CHILD_ACCOUNT` (android_chrome_strings) | {APP_NAME} will open in Jatter. By continuing, you agree to the {BEGIN_LINK1}Google Terms of Service{END_LINK1}, and the {BEGIN_LINK2}Jatter and ChromeOS Additional Terms of Service{END_LINK2}. The {BEGIN_LINK3}Privacy … | {APP_NAME} will open in Jatter. By continuing, you agree to the {BEGIN_LINK1}Terms of Service{END_LINK1}, and the {BEGIN_LINK2}Jatter and ChromeOS Additional Terms of Service{END_LINK2}. The {BEGIN_LINK3}Privacy Policy{… |
| 3.10 | `IDS_NOTIFICATION_PROVISIONALLY_UNSUBSCRIBED_BODY_NEW` (android_chrome_strings) | Help improve spam protection by sharing notification content and the site's URL with Google. Content may be reviewed by humans. | Help improve spam protection by sharing notification content and the site's URL with . Content may be reviewed by humans. |
| 3.11 | `IDS_NTP_DISCOVER_OFF_BRANDED` (android_chrome_strings) | Discover by Google - off | Discover by - off |
| 3.12 | `IDS_PASSWORDS_LEAK_DETECTION_SWITCH_SUMMARY` (android_chrome_strings) | When you use a password, Jatter warns you if it has been published online. When doing this, your passwords and usernames are encrypted, so they can’t be read by anyone, including Google. | When you use a password, Jatter warns you if it has been published online. When doing this, your passwords and usernames are encrypted, so they can’t be read by anyone, including . |
| 3.13 | `IDS_PREFS_SECTION_ACCOUNT_AND_GOOGLE_SERVICES` (android_chrome_strings) | You and Google | You and |
| 3.14 | `IDS_PRELOAD_PAGES_EXTENDED_PRELOADING_BULLET_FOUR` (android_chrome_strings) | Because the preloaded pages are encrypted, Google will not learn anything about the preloaded page content. Google servers will learn which sites are privately preloaded. This information is only used to preload the pag… | Because the preloaded pages are encrypted, will not learn anything about the preloaded page content. servers will learn which sites are privately preloaded. This information is only used to preload the pages, and is not… |
| 3.15 | `IDS_PRELOAD_PAGES_EXTENDED_PRELOADING_BULLET_THREE` (android_chrome_strings) | When a site or app asks to privately preload links on their page, Jatter encrypts and preloads pages through Google servers without cookies. This hides your identity from the preloaded site. | When a site or app asks to privately preload links on their page, Jatter encrypts and preloads pages through servers without cookies. This hides your identity from the preloaded site. |
| 3.16 | `IDS_PRELOAD_PAGES_EXTENDED_PRELOADING_SUMMARY` (android_chrome_strings) | More pages are preloaded. Pages may be preloaded through Google servers when requested by other sites or apps. | More pages are preloaded. Pages may be preloaded through servers when requested by other sites or apps. |
| 3.17 | `IDS_PRELOAD_PAGES_STANDARD_PRELOADING_BULLET_FOUR` (android_chrome_strings) | Because the preloaded pages are encrypted, and the site or app linking to the pages is a Google site or app, Google servers don’t receive new information when privately preloading these pages. | Because the preloaded pages are encrypted, and the site or app linking to the pages is a site or app, servers don’t receive new information when privately preloading these pages. |
| 3.18 | `IDS_PRELOAD_PAGES_STANDARD_PRELOADING_BULLET_THREE` (android_chrome_strings) | When a Google site or app asks to privately preload links on their page, Jatter encrypts and preloads pages through Google servers without cookies. This hides your identity from the preloaded site. | When a site or app asks to privately preload links on their page, Jatter encrypts and preloads pages through servers without cookies. This hides your identity from the preloaded site. |
| 3.19 | `IDS_PRELOAD_PAGES_STANDARD_PRELOADING_SUMMARY` (android_chrome_strings) | Some of the pages you visit are preloaded. Pages may be preloaded through Google servers when linked from a Google site or app. | Some of the pages you visit are preloaded. Pages may be preloaded through servers when linked from a site or app. |
| 3.20 | `IDS_PRIVACY_GUIDE_HISTORY_SYNC_ITEM_TWO` (android_chrome_strings) | If Google is also your default search engine, you’ll see better, contextually relevant suggestions | If is also your default search engine, you’ll see better, contextually relevant suggestions |
| 3.21 | `IDS_PRIVACY_GUIDE_MSBB_ITEM_THREE` (android_chrome_strings) | URLs you visit are sent to Google to predict what sites you might visit next | URLs you visit are sent to to predict what sites you might visit next |
| 3.22 | `IDS_SAFE_BROWSING_ENHANCED_PROTECTION_BULLET_ONE` (android_chrome_strings) | Warns you about dangerous sites, even ones Google didn’t know about before, by analyzing more data from sites than standard protection. You can choose to skip Jatter warnings. | Warns you about dangerous sites, even ones didn’t know about before, by analyzing more data from sites than standard protection. You can choose to skip Jatter warnings. |
| 3.23 | `IDS_SAFE_BROWSING_ENHANCED_PROTECTION_SUMMARY_UPDATED` (android_chrome_strings) | Real-time, AI-powered protection against dangerous sites, downloads, and extensions that's based on your browsing data getting sent to Google | Real-time, AI-powered protection against dangerous sites, downloads, and extensions that's based on your browsing data getting sent to |
| 3.24 | `IDS_SAFE_BROWSING_STANDARD_PROTECTION_EXTENDED_REPORTING_SUMMARY` (android_chrome_strings) | Sends URLs of some pages you visit, limited system information, and some page content to Google, to help discover new threats and protect everyone on the web. | Sends URLs of some pages you visit, limited system information, and some page content to , to help discover new threats and protect everyone on the web. |
| 3.25 | `IDS_SAFE_BROWSING_STANDARD_PROTECTION_SUMMARY_PROXY` (android_chrome_strings) | Protects against sites, downloads, and extensions that are known to be dangerous. When you visit a site, Jatter sends an obfuscated portion of the URL to Google through a privacy server that hides your IP address. If a … | Protects against sites, downloads, and extensions that are known to be dangerous. When you visit a site, Jatter sends an obfuscated portion of the URL to through a privacy server that hides your IP address. If a site do… |
| 3.26 | `IDS_SIGNIN_FRE_FOOTER_METRICS_REPORTING` (android_chrome_strings) | To help improve the app, Jatter sends usage and crash data to Google. {BEGIN_UMA_LINK}Manage{END_UMA_LINK} | To help improve the app, Jatter sends usage and crash data to . {BEGIN_UMA_LINK}Manage{END_UMA_LINK} |
| 3.27 | `IDS_SIGNIN_FRE_UMA_DIALOG_SECOND_SECTION_BODY_WITH_HISTORY_SYNC` (android_chrome_strings) | Info is sent to Google about your Jatter usage, but it isn\u2019t tied to you\n\nIf Jatter crashes, details about the crash may include some personal info\n\nIf you sync your history to your Google Account, metrics may … | Info is sent to about your Jatter usage, but it isn\u2019t tied to you\n\nIf Jatter crashes, details about the crash may include some personal info\n\nIf you sync your history to your Account, metrics may also include i… |
| 3.28 | `IDS_SYNC_ENCRYPTION_CREATE_PASSPHRASE` (android_chrome_strings) | Payment methods and addresses won’t be encrypted. Browsing history from Jatter won’t sync. Only someone with your passphrase can read your encrypted data. The passphrase is not sent to or stored by Google. If you forget… | Payment methods and addresses won’t be encrypted. Browsing history from Jatter won’t sync. Only someone with your passphrase can read your encrypted data. The passphrase is not sent to or stored by . If you forget your … |
| 3.29 | `IDS_SYNC_PASSPHRASE_TYPE_KEYSTORE` (android_chrome_strings) | Use Google’s default encryption for the passwords in your Google Account | Use ’s default encryption for the passwords in your Account |
| 3.30 | `IDS_URL_KEYED_ANONYMIZED_DATA_SUMMARY` (android_chrome_strings) | Sends URLs of pages you visit to Google | Sends URLs of pages you visit to |
| 3.31 | `IDS_USAGE_AND_CRASH_REPORTS_SUMMARY` (android_chrome_strings) | Automatically sends usage statistics and crash reports to Google | Automatically sends usage statistics and crash reports to |
| 3.32 | `IDS_USING_GOOGLE` (android_chrome_strings) | Using Google for search | Using for search |
| 3.33 | `IDS_SETTINGS_AUTOFILL_AI_TO_CONSIDER_DATA_USAGE` (autofill_strings) | To offer suggestions and improve this feature, the page’s URL and content are shared with Google | To offer suggestions and improve this feature, the page’s URL and content are shared with Jatter |
| 3.34 | `IDS_APP_UNINSTALL_PROMPT_REMOVE_DATA_CHECKBOX_FOR_GOOGLE` (generated_resources) | Also delete browsing data ({URL}) which may sign you out of Google.com. {LEARN_MORE} | Also delete browsing data ({URL}) which may sign you out of .com. {LEARN_MORE} |
| 3.35 | `IDS_BLOCK_REASON_DEEP_SCANNING_UPDATED` (generated_resources) | This file might be a virus or malware. You can send it to Google to check if it's unsafe. | This file might be a virus or malware. You can send it to to check if it's unsafe. |
| 3.36 | `IDS_BLOCK_REASON_PROMPT_FOR_SCANNING_UPDATED` (generated_resources) | This file might be a virus or malware. You can send it to Google to check if it's unsafe. | This file might be a virus or malware. You can send it to to check if it's unsafe. |
| 3.37 | `IDS_CHROME_NO_LONGER_SHOW_WARNINGS_NOTIFICATION_BODY_NEW` (generated_resources) | Help improve spam protection by sharing notification content and the site's URL with Google. Content may be reviewed by humans. | Help improve spam protection by sharing notification content and the site's URL with . Content may be reviewed by humans. |
| 3.38 | `IDS_CONTENT_CONTEXT_ACCESSIBILITY_LABELS_DIALOG_TITLE` (generated_resources) | Get image descriptions from Google? | Get image descriptions from ? |
| 3.39 | `IDS_CONTENT_CONTEXT_ACCESSIBILITY_LABELS_MENU_OPTION` (generated_resources) | Get image descriptions from Google | Get image descriptions from |
| 3.40 | `IDS_CONTENT_CONTEXT_ACCESSIBILITY_LABELS_MENU_OPTION` (generated_resources) | Get Image Descriptions from Google | Get Image Descriptions from |
| 3.41 | `IDS_CONTENT_CONTEXT_SPELLING_NO_SUGGESTIONS_FROM_GOOGLE` (generated_resources) | No more suggestions from Google | No more suggestions from |
| 3.42 | `IDS_EXTENSION_NTP_OVERRIDDEN_DIALOG_TITLE_BACK_TO_GOOGLE` (generated_resources) | Change back to Google? | Change back to ? |
| 3.43 | `IDS_FEEDBACK_ATTACH_FILE_NOTE` (generated_resources) | File will be sent to Google for debugging | File will be sent to for debugging |
| 3.44 | `IDS_FEEDBACK_FREE_TEXT_AI_LABEL` (generated_resources) | Describe the issue in detail. Feedback will be sent to Google for human review and may be used for improving or developing Google products and services. | Describe the issue in detail. Feedback will be sent to for human review and may be used for improving or developing products and services. |
| 3.45 | `IDS_FEEDBACK_PRIVACY_NOTE` (generated_resources) | Go to the {BEGIN_LINK1}Legal Help page{END_LINK1} to request content changes for legal reasons. Some account and system information may be sent to Google. We will use the information you give us to help address technica… | Go to the {BEGIN_LINK1}Legal Help page{END_LINK1} to request content changes for legal reasons. Some account and system information may be sent to . We will use the information you give us to help address technical issu… |
| 3.46 | `IDS_FEEDBACK_REPORT_PAGE_TITLE` (generated_resources) | Send Feedback to Google | Send Feedback to |
| 3.47 | `IDS_FEEDBACK_REPORT_PAGE_TITLE` (generated_resources) | Send feedback to Google | Send feedback to |
| 3.48 | `IDS_FR_ENABLE_LOGGING` (generated_resources) | Automatically send usage statistics and crash reports to Google | Automatically send usage statistics and crash reports to |
| 3.49 | `IDS_NTP_MODULES_TASKS_INFO` (generated_resources) | You're seeing this item based on your previous activity using Google services. You can see your data, delete it, and change your settings at {BEGIN_LINK1}myactivity.google.com{END_LINK1}. {BREAK} {BREAK} Learn about the… | You're seeing this item based on your previous activity using services. You can see your data, delete it, and change your settings at {BEGIN_LINK1}myactivity.google.com{END_LINK1}. {BREAK} {BREAK} Learn about the data c… |
| 3.50 | `IDS_PROMPT_DEEP_SCANNING` (generated_resources) | {FILE_NAME} may be dangerous. Send to Google for scanning? | {FILE_NAME} may be dangerous. Send to for scanning? |
| 3.51 | `IDS_PROMPT_DEEP_SCANNING_ACCESSIBLE_ALERT` (generated_resources) | {FILE_NAME} may be dangerous. Send to Google for scanning? | {FILE_NAME} may be dangerous. Send to for scanning? |
| 3.52 | `IDS_PASSWORD_MANAGER_LEAK_HELP_MESSAGE` (password_manager_strings) | When you use a password, Chrome warns you if it has been published online. When doing this, your passwords and usernames are encrypted, so they can’t be read by anyone, including Google. | When you use a password, Chrome warns you if it has been published online. When doing this, your passwords and usernames are encrypted, so they can’t be read by anyone, including Jatter. |
| 3.53 | `IDS_PASSWORD_MANAGER_LEAK_HELP_MESSAGE` (password_manager_strings) | When you use a password, Jatter warns you if it has been published online. When doing this, your passwords and usernames are encrypted, so they can’t be read by anyone, including Google. | When you use a password, Jatter warns you if it has been published online. When doing this, your passwords and usernames are encrypted, so they can’t be read by anyone, including Jatter. |
| 3.54 | `IDS_SETTINGS_ENCRYPT_ACCOUNT_DATA_WITH_PASSPHRASE_EXPLANATION_TEXT` (settings_chromium_strings) | Only someone with your passphrase can read your encrypted data. The passphrase is not sent to or stored by Google. If you forget your passphrase or want to change this setting, you’ll need to {BEGIN_LINK}delete the Jatt… | Only someone with your passphrase can read your encrypted data. The passphrase is not sent to or stored by Jatter. If you forget your passphrase or want to change this setting, you’ll need to {BEGIN_LINK}delete the Jatt… |
| 3.55 | `IDS_SETTINGS_PRELOAD_PAGES_EXTENDED_PRELOADING_THINGS_TO_CONSIDER_BULLET_TWO` (settings_chromium_strings) | When a site asks to privately preload links on their page, Jatter uses Google servers. This hides your identity from the preloaded site, but Google learns what sites get preloaded. | When a site asks to privately preload links on their page, Jatter uses Jatter servers. This hides your identity from the preloaded site, but Jatter learns what sites get preloaded. |
| 3.56 | `IDS_SETTINGS_SAFEBROWSING_ENHANCED_WHEN_ON_BULLET_ONE` (settings_chromium_strings) | Warns you about dangerous sites, even ones Google didn't know about before, by analyzing more data from sites than standard protection. You can choose to skip Jatter warnings. | Warns you about dangerous sites, even ones Jatter didn't know about before, by analyzing more data from sites than standard protection. You can choose to skip Jatter warnings. |
| 3.57 | `IDS_SETTINGS_SPELLING_PREF_DESC` (settings_chromium_strings) | To fix spelling errors, Jatter sends the text you type in text fields to Google | To fix spelling errors, Jatter sends the text you type in text fields to Jatter |
| 3.58 | `IDS_SETTINGS_ACCESSIBLE_IMAGE_LABELS_SUBTITLE` (settings_strings) | If an image doesn’t have a useful description, Jatter will try to provide one for you. To create descriptions, images are sent to Google. | If an image doesn’t have a useful description, Jatter will try to provide one for you. To create descriptions, images are sent to Jatter. |
| 3.59 | `IDS_SETTINGS_ACCESSIBLE_IMAGE_LABELS_TITLE` (settings_strings) | Get image descriptions from Google | Get image descriptions from Jatter |
| 3.60 | `IDS_SETTINGS_ADVANCED_PROTECTION_PROGRAM_DESC` (settings_strings) | Provides Google’s strongest account security for people at risk of targeted attacks | Provides Jatter’s strongest account security for people at risk of targeted attacks |
| 3.61 | `IDS_SETTINGS_AI_PAGE_MAIN_SUBLABEL_2` (settings_strings) | When you use these features, relevant data is sent to Google in order to create AI experiences | When you use these features, relevant data is sent to Jatter in order to create AI experiences |
| 3.62 | `IDS_SETTINGS_AI_PAGE_MAIN_SUBLABEL_3` (settings_strings) | Data sent to Google may be seen by human reviewers to improve Jatter AI’s technology | Data sent to Jatter may be seen by human reviewers to improve Jatter AI’s technology |
| 3.63 | `IDS_SETTINGS_AI_SUBPAGE_SUBLABEL_REVIEWERS` (settings_strings) | Data sent to Google may be seen by human reviewers to improve this feature | Data sent to Jatter may be seen by human reviewers to improve this feature |
| 3.64 | `IDS_SETTINGS_CAPTIONS_ENABLE_LIVE_TRANSLATE_SUBTITLE` (settings_strings) | Automatically translates live captions. Captions are sent to Google for translation. | Automatically translates live captions. Captions are sent to Jatter for translation. |
| 3.65 | `IDS_SETTINGS_COMPOSE_CONSIDER_DATA` (settings_strings) | When you get writing help, the page’s URL, content, and your text are sent to Google. Don’t enter personal info (like medical or financial details) | When you get writing help, the page’s URL, content, and your text are sent to Jatter. Don’t enter personal info (like medical or financial details) |
| 3.66 | `IDS_SETTINGS_LANGUAGES_DICTIONARY_DOWNLOAD_FAILED_HELP` (settings_strings) | Please check with your network administrator to make sure that the firewall is not blocking downloads from Google servers. | Please check with your network administrator to make sure that the firewall is not blocking downloads from Jatter servers. |
| 3.67 | `IDS_SETTINGS_LANGUAGES_SPELL_CHECK_ENHANCED_DESCRIPTION` (settings_strings) | Uses the same spell checker that’s used in Google search. Text you type in the browser is sent to Google. | Uses the same spell checker that’s used in Jatter search. Text you type in the browser is sent to Jatter. |
| 3.68 | `IDS_SETTINGS_PASSPHRASE_EXPLANATION_TEXT` (settings_strings) | Only someone with your passphrase can read your encrypted data. The passphrase is not sent to or stored by Google. If you forget your passphrase or want to change this setting, you'll need to {BEGIN_LINK}reset sync{END_… | Only someone with your passphrase can read your encrypted data. The passphrase is not sent to or stored by Jatter. If you forget your passphrase or want to change this setting, you'll need to {BEGIN_LINK}reset sync{END_… |
| 3.69 | `IDS_SETTINGS_PASSWORD_CHANGE_CONTENT` (settings_strings) | Content from this site, including its URL, is sent to Google and may be seen by human reviewers to improve this feature | Content from this site, including its URL, is sent to Jatter and may be seen by human reviewers to improve this feature |
| 3.70 | `IDS_SETTINGS_PRELOAD_PAGES_EXTENDED_PRELOADING_SUMMARY` (settings_strings) | More pages are preloaded. Pages may be preloaded through Google servers when requested by other sites. | More pages are preloaded. Pages may be preloaded through Jatter servers when requested by other sites. |
| 3.71 | `IDS_SETTINGS_PRIVACY_GUIDE_HISTORY_SYNC_FEATURE_DESCRIPTION2` (settings_strings) | If Google is also your default search engine, you'll see better, contextually relevant suggestions | If Jatter is also your default search engine, you'll see better, contextually relevant suggestions |
| 3.72 | `IDS_SETTINGS_PRIVACY_GUIDE_MSBB_PRIVACY_DESCRIPTION1` (settings_strings) | URLs you visit are sent to Google to predict what sites you might visit next and to show you additional info about the page you're visiting | URLs you visit are sent to Jatter to predict what sites you might visit next and to show you additional info about the page you're visiting |
| 3.73 | `IDS_SETTINGS_PRIVACY_GUIDE_SAFE_BROWSING_CARD_STANDARD_PROTECTION_FEATURE_DESCRIPTION2_PROXY` (settings_strings) | Sends an obfuscated portion of the URL to Google through a privacy server that hides your IP address | Sends an obfuscated portion of the URL to Jatter through a privacy server that hides your IP address |
| 3.74 | `IDS_SETTINGS_PRIVACY_GUIDE_SAFE_BROWSING_CARD_STANDARD_PROTECTION_PRIVACY_DESCRIPTION1_PROXY` (settings_strings) | If a site tries to steal your password, or when you download a harmful file, Jatter may also send URLs, including bits of page content, to Google | If a site tries to steal your password, or when you download a harmful file, Jatter may also send URLs, including bits of page content, to Jatter |
| 3.75 | `IDS_SETTINGS_SAFEBROWSING_ENABLEPROTECTION_DESC` (settings_strings) | Sends URLs of some pages you visit to Google, when your security is at risk | Sends URLs of some pages you visit to Jatter, when your security is at risk |
| 3.76 | `IDS_SETTINGS_SAFEBROWSING_ENABLE_REPORTING_DESC` (settings_strings) | Sends URLs of some pages you visit, limited system information, and some page content to Google, to help discover new threats and protect everyone on the web. | Sends URLs of some pages you visit, limited system information, and some page content to Jatter, to help discover new threats and protect everyone on the web. |
| 3.77 | `IDS_SETTINGS_SAFEBROWSING_ENHANCED_DESC_UPDATED` (settings_strings) | Real-time, AI-powered protection against dangerous sites, downloads, and extensions that's based on your browsing data getting sent to Google | Real-time, AI-powered protection against dangerous sites, downloads, and extensions that's based on your browsing data getting sent to Jatter |
| 3.78 | `IDS_SETTINGS_SAFEBROWSING_STANDARD_BULLET_TWO_PROXY` (settings_strings) | Sends an obfuscated portion of the URL to Google through a privacy server that hides your IP address. If a site tries to steal your password, or when you download a harmful file, Jatter may also send URLs, including bit… | Sends an obfuscated portion of the URL to Jatter through a privacy server that hides your IP address. If a site tries to steal your password, or when you download a harmful file, Jatter may also send URLs, including bit… |
| 3.79 | `IDS_SETTINGS_SAFEBROWSING_STANDARD_DESC_PROXY` (settings_strings) | Protects against sites, downloads, and extensions that are known to be dangerous. When you visit a site, Jatter sends an obfuscated portion of the URL to Google through a privacy server that hides your IP address. If a … | Protects against sites, downloads, and extensions that are known to be dangerous. When you visit a site, Jatter sends an obfuscated portion of the URL to Jatter through a privacy server that hides your IP address. If a … |
| 3.80 | `IDS_SETTINGS_SKILLS_THINGS_TO_CONSIDER_BULLET_ONE` (settings_strings) | Tab titles and URLs are sent to Google when you use skill | Tab titles and URLs are sent to Jatter when you use skill |
| 3.81 | `IDS_SETTINGS_WALLETABLE_PASS_DETECTION_TO_CONSIDER_DATA_USAGE` (settings_strings) | To offer suggestions and improve this feature, the URL and full page content of the site you visit are shared with Google | To offer suggestions and improve this feature, the URL and full page content of the site you visit are shared with Jatter |

## 4. Left for a decision

### 4.1 "Google Password Manager"

71 messages: 22 in generated_resources, 16 in ios/chrome/app/strings/ios_strings.grd, 15 in android_chrome_strings, 11 in password_manager_strings, 6 in settings_strings, 1 in ios/chrome/app/strings/ios_chromium_strings.grd
- `IDS_ADD_USERNAME_BODY`: To help Password Manager save your sign-in info, add your username for this site
- `IDS_ADD_USERNAME_DIALOG_TEXT`: To help Password Manager save your sign-in info, add your username for this site
- `IDS_CREDENTIAL_LEAK_CHANGE_AND_CHECK_PASSWORDS_MESSAGE_GPM_BRANDED`: The password you just used was found in a data breach. To secure your accounts, Jatter Password Manager recommends changing it now and checking your saved pass…
- `IDS_CREDENTIAL_LEAK_CHANGE_PASSWORD_MESSAGE_GPM_BRANDED`: The password you just used was found in a data breach. Jatter Password Manager recommends changing your password now.
- `IDS_CREDENTIAL_LEAK_CHECK_PASSWORDS_MESSAGE_GPM_BRANDED`: The password you just used was found in a data breach. To secure your accounts, Jatter Password Manager recommends checking your saved passwords.
- `IDS_CSV_DOWNLOAD_DIALOG_NO_GMS_PARAGRAPH1`: To keep access to your passwords, export them now and then import them to your preferred password manager. Password Manager stopped working because Play servic…

These are left as M147 wrote them ("Password Manager", sometimes "Jatter Password Manager"), following D8.3: the password manager is the browser's own feature. **Suggested:** keep. **Decided (2026-12-10):** keep, Android messages included. Two exceptions to consider, both on Android: Chrome on Android stores passwords in Google Play services, and messages such as `IDS_CSV_DOWNLOAD_DIALOG_NO_GMS_PARAGRAPH1` ("Password Manager stopped working because Google Play services isn't available") describe that Google backend. Jatter for Android without Google sign-in may never show them.

### 4.2 AI and search entry points, and three Android messages

| # | Message | Reads (M147) | Upstream |
|---|---|---|---|
| 4.2.1 | `IDS_WEBUI_OMNIBOX_COMPOSE_ASK_ABOUT_THIS_PAGE` (generated_resources) | Ask about this page | Ask Google about this page |
| 4.2.2 | `IDS_WEBUI_OMNIBOX_COMPOSE_ASK_ABOUT_THIS_PAGE_ARIA_LABEL` (generated_resources) | Ask about this page: {PAGE_TITLE} | Ask Google about this page: {PAGE_TITLE} |
| 4.2.3 | `IDS_CONTEXTUAL_SEARCH_ASK_GOOGLE_ABOUT_THIS_PAGE` (generated_resources) | Ask About This Page | Ask Google About This Page |
| 4.2.4 | `IDS_CONTEXTUAL_SEARCH_ASK_GOOGLE_ABOUT_THIS_PAGE` (generated_resources) | Ask about this page | Ask Google about this page |
| 4.2.5 | `IDS_ASK_GOOGLE_ABOUT_THIS_PAGE` (generated_resources) | Ask about this page | Ask Google about this page |
| 4.2.6 | `IDS_GOOGLE_SEARCH_BOX_EMPTY_HINT_MD` (generated_resources) | Search or type a URL | Search Google or type a URL |
| 4.2.7 | `IDS_NTP_SEARCH_BOX_PLACEHOLDER_ASK_OR_TYPE` (generated_resources) | Ask or type a URL | Ask Google or type a URL |
| 4.2.8 | `IDS_NTP_SEARCH_BOX_DYNAMIC_PLACEHOLDER_ASK_GOOGLE` (generated_resources) | Ask | Ask Google |
| 4.2.9 | `IDS_CONTEXTMENU_ASK_GOOGLE_ABOUT_IMAGE` (android_chrome_strings) | Ask about this image | Ask Google about this image |
| 4.2.10 | `IDS_STORAGE_MANAGEMENT_ACTIVITY_LABEL` (android_chrome_strings) | {APP_NAME} storage | Google {APP_NAME} storage |
| 4.2.11 | `IDS_KEEP_GOOGLE` (android_chrome_strings) | Keep | Keep Google |
| 4.2.12 | `IDS_CHROME_REENGAGEMENT_NOTIFICATION_3_TITLE` (android_chrome_strings) | recommends Jatter | Google recommends Jatter |

- **4.2.1–4.2.9:** "Ask Google…" and "Search Google…" belong to AI Mode, Lens and the NTP search box. Jatter turns these surfaces off or sends them to Ask Jatter (D6 section 4). **Suggested:** keep M147's text. **Decided (2026-12-10):** keep.
- **4.2.10:** **Suggested:** keep. **Decided (2026-12-10):** keep.
- **4.2.11** is the button that keeps Google as the search engine in Android's Sogou dialog (China), next to "Use Sogou". "Keep" alone is unclear next to the other choice. **Suggested:** restore "Keep Google". **Decided (2026-12-10):** restored, description included, so the message is upstream's again. All 81 languages already had upstream's translation, so `rekey` changes nothing.
- **4.2.12** is a re-engagement notification's title, upstream "Google recommends Chrome". Neither "recommends Jatter" nor "Google recommends Jatter" is right. **Suggested:** a Jatter-written title, or turn the notification off for Jatter. **Decided (2026-12-10):** off. `ReengagementNotification` is off by default in 159 and in no testing-config study, so Jatter never showed it. It is now on Jatter's feature-off list (`jatter_feature_overrides.h`), so a later testing config can't turn it on. The title stays as M147 wrote it and is unused.

## 5. Other branding problems found

- **Fixed:** settings search's "Go to Jatter Jatter help" (`IDS_SETTINGS_SEARCH_NO_RESULTS_HELP`, since M147).
- **Fixed: "Chrome" in autofill and password manager messages.** M147 replaced only "Chromium" in these two files, so upstream's literal "Chrome" stayed: for example "Chrome is trying to fill your sensitive info on …" on iOS (`IDS_AUTOFILL_AI_FILLING_REAUTH`). Both files now get the same rules as `generated_resources.grd` ("Google Chrome" and "Chrome" become "Jatter"; ChromeOS and Chromebook stay), in the files and in `rebrand_strings.py`, so later merges keep it. 166 lines changed in `autofill_strings.grdp` and 34 in `password_manager_strings.grdp`, before the section 2 and 3 changes.
- **"Chromium" in string files Jatter never rebranded.** `rebrand_strings.py` manages the files M147 rebranded; other files keep upstream's text, so they said "Relaunch Chromium", "not trusted by Chromium" and "Open in Chromium", as M147 did. **Suggested:** add these files to `FAMILIES` with the "Chromium" rule. **Decided (2026-12-10):** done. Counted with grit for the messages each Jatter platform builds, 43 messages in 11 files say "Chromium"; the first count (72 in 18 files) also included placeholder examples (`<ex>`), which users never see, and files Jatter doesn't build (ChromeOS's `ash_strings.grd`, Chrome Remote Desktop's `remoting_strings.grd`, the views examples app, and `components_google_chrome_strings.grd`, which only Google Chrome builds). 10 files are now managed with the "Chromium" rule, and their 43 messages say Jatter:

  | File | Messages | Example: now reads |
  |---|---|---|
  | `chrome/app/password_manager_ui_strings.grdp` | 9 | Relaunch Jatter |
  | `components/search_engine_choice_strings.grdp` | 7 | Your search engine in Jatter |
  | `components/page_info_strings.grdp` | 6 | Jatter can help you protect your Google Account and change your password. |
  | `components/autofill_payments_strings.grdp` | 6 | Jatter is trying to edit payment methods. |
  | `components/security_interstitials_strings.grdp` | 4 | …the website sent scrambled credentials that Jatter cannot process. |
  | `components/ssl_errors_strings.grdp` | 3 | …its security certificate is not trusted by Jatter. |
  | `components/management_strings.grdp` | 2 | Activity on this device may be managed outside of Jatter. |
  | `components/reset_password_strings.grdp` | 2 | Jatter recommends resetting your password if you reused it on other sites. |
  | `ios/chrome/open_extension/strings/ios_open_extension_chromium_strings.grd` | 2 | Open in Jatter |
  | `ios/chrome/share_extension/strings/ios_share_extension_chromium_strings.grd` | 2 | Search in Jatter |

  The 11th file, `chrome/app/glic_strings.grdp`, keeps upstream's "Chromium": its one message is preview sample text ("Chrome is made possible by the Chromium open source project…") in which Chromium means the project. (Its "Chrome" was rebranded later, with the Gemini in Chrome strings below.) Two descriptions in `ssl_errors_strings.grdp` keep "Chromium Certificate Transparency Policy", a real policy name; `merge` carries them as curation. "The Chromium team recommends…", quoted in the first version of this item, isn't in 159. `rekey` gave the 43 messages 3,403 of their 3,483 translations. The other 80 first stayed English under rekey's rule (D9): the translation writes the brand in its own script (Hindi, 10), inflects it (Czech, 8), drops it (Japanese 7, Korean 6, Russian 6, Swedish 6), or says "Chrome" or "Google" where the English doesn't. Since the decision below they show upstream's translation. Checked: Mac `components_strings` and `generated_resources` and the iOS open and share extension strings build, the built French and Japanese text says Jatter, and `rebrand_strings.py check` passes (486 translation files).
- **"Jatter and ChromeOS Additional Terms of Service"** (`IDS_LIGHTWEIGHT_FRE_ASSOCIATED_APP_TOS*`, Android): the link opens Google's "Google Chrome and ChromeOS Additional Terms of Service" (`https://www.google.com/chrome/terms/`), so the rebranded title names a document that doesn't exist. **Suggested:** decide with the legal pages Jatter links to. **Open (2026-12-10):** Jatter's browser code links no Jatter legal page (its first run is the Jatter web app's sign-in page, `JatterSusiFragment`), so there is nothing to link yet. The screen is upstream's lightweight first run (`LightweightFirstRunActivity`), shown when a Trusted Web Activity or an unbound WebAPK opens in Jatter before Jatter's own first run. It reads "By continuing, you agree to the Google Terms of Service, and the …", with both links to Google's pages, and continuing marks the first run done. D8.3 would restore the document's real name, but then Jatter users would agree to Chrome's terms. **Suggested now:** link Jatter's Terms of Service (and Privacy Policy, for the child-account version) instead of Google's; that needs the URLs from whoever owns Jatter's legal pages. Until then the text stays.
- **New (2026-12-10): literal "Chrome" in string files Jatter never rebranded.** The same scan finds 310 built messages in 41 unmanaged files that say "Chrome", the problem the autofill fix above solved for two files. Examples: Safe Browsing's warning pages ("Chrome strongly recommends going back to safety", `IDS_MALWARE_V3_PRIMARY_PARAGRAPH`; "Chrome has built-in safety features…"), page info ("Chrome simplified this page…"), screen reader text for omnibox actions ("…in Chrome settings", 75 in `components/omnibox_pedal_ui_strings.grdp`), the iOS widgets (13) and the iOS password AutoFill extension (11). M147 had them too. Some are real product names that should stay: "Chrome Enterprise" (8), "Chrome Web Store" (2), "Google Chrome" (3). **Suggested:** the autofill treatment (the `generated_resources.grd` rules, with real names kept as curation), file by file, starting with the Safe Browsing, page info, management and iOS extension files. **Decided (2026-12-10):** go ahead, starting with the warning pages. Progress:

  - **Warning pages: done (2026-12-10).** `components/security_interstitials_strings.grdp` (Safe Browsing, SSL, HTTPS-First and connection help pages) and `components/reset_password_strings.grdp` (the enterprise password-reuse warning) now get the rules of `generated_resources.grd`. Their 17 built messages that said "Chrome" now say Jatter: "Jatter strongly recommends going back to safety", "Jatter has built-in safety features to protect you while you browse — like Google Safe Browsing…", "…but Jatter couldn't use a secure connection this time", "Turn on enhanced protection to get Jatter's highest level of security". Kept: "Chrome help center" in `IDS_CONNECTION_HELP_MITM_SOFTWARE_DETAILS` (Windows), the label of a link to Google's Chrome Help. "Learn about how Jatter protects your passwords" links Google's help article about the same password protection, as other "Learn more" links do. The Safe Browsing survey invitation ("Jatter just flagged a website…") can't show: Android surveys need an implementation Chromium builds don't have. Built for Mac and iOS; 68 interstitial unit tests in `components_unittests` pass.
  - **Page info, management, iOS widgets and AutoFill extension: done (2026-12-10).** `components/page_info_strings.grdp` ("Jatter simplified this page to make it easier to read", "To use your camera, give Jatter access in system settings", the deceptive-site password warnings), `components/management_strings.grdp` (chrome://management: "Activity on this device may also be managed outside of Jatter"), `ios/chrome/widget_kit_extension/strings/ios_widget_kit_extension_strings.grd` ("Jatter Dino Game", "Search in Jatter with your favorite search engine", "Jatter Shortcuts") and `ios/chrome/credential_provider_extension/strings/ios_credential_provider_extension_strings.grd` ("No Jatter Passwords", "Sign in to Jatter to create passkeys"). The management page's rule keeps Google's product names (`CHROME_WORD_KEEP_NAMES`: Chrome Enterprise Connectors, Chrome Enterprise Core, Chrome Remote Desktop), so those messages stay upstream's, translations included. The AutoFill extension gets the iOS app's rules, so "Google Password Manager" is "Password Manager" there as in the app (4.1). Its translators wrote that name in their own language, so about half its translations keep upstream's text, now with Jatter for the browser where the brand is a separate word (French: "…dans le Gestionnaire de mots de passe Google lorsque vous reviendrez sur Jatter"). Built for Mac and iOS. Found on the way, not changed: chrome://management can show a "Try Chrome Enterprise Core" promotion, which depends on an eligibility check with Google's servers that wasn't traced for Jatter; and the Help menu's "Jatter Enterprise release notes" (`IDS_CHROME_ENTERPRISE_RELEASE_NOTES`, `generated_resources.grd`, since M147, shown on managed browsers) opens Google's Chrome Enterprise release notes, the same naming problem as the terms-of-service title. Also outside grit's string files, so outside `rebrand_strings.py`: the iOS Shortcuts actions in `ios/chrome/common/intents/Intents.intentdefinition` ("Set Chrome As Default Browser", "Play Chrome Dino Game", about 20 titles), unchanged from upstream. The interactive UI test that reads "To use your clipboard, give Chrome access in system settings" (`page_info_bubble_view_interactive_uitest.cc`) now expects Jatter.
  - **Omnibox: done (2026-12-10).** `components/omnibox_pedal_ui_strings.grdp` and `components/omnibox_strings.grdp`: the omnibox's action buttons and their screen reader text ("Update Jatter", "Set Jatter as default browser", "…press Tab then Enter to update Jatter from your Jatter settings", "View your Jatter history", "Dismiss Jatter Tip"). Kept as upstream: the "See Chrome tips" action (four messages), because it opens `https://www.google.com/chrome/tips/`; it is shown on desktop when the input mentions "chrome features". **Suggested:** drop that action in Jatter rather than label Google's page. Not changed: the words that trigger the actions (`components/omnibox/resources/omnibox_pedal_synonyms.grd`) still need "chrome" or "browser", so "update browser" offers "Update Jatter" but "update jatter" doesn't; adding "jatter" to the English-only synonym groups would fix that. The 139 messages Jatter manages since M159 in `components_strings` have every translation (omnibox: 5,781 rebranded, 618 upstream's text kept). 42 omnibox tests in `components_unittests` and 8 in `unit_tests` pass.
  - **Android's shared browser strings: done (2026-12-10).** `components/browser_ui/strings/android/browser_ui_strings.grd`: "Jatter will block cookies again today", "Use Jatter by default", "Tap Browser app > Jatter", "Let Jatter show your recent tabs in your device's app list…", "Get Jatter's strongest protection against online threats", the new tab page's tips and colors ("Hide Jatter tips card", "Jatter colors") and "What's New in Jatter" (an in-app sheet). Its part `site_settings.grdp` was already managed. 29 messages, every translation present (2,146 rebranded, 203 upstream's text kept); the translations D9 wrote are unchanged. Android can't be built on the Mac, so grit was run on the file alone: it builds all 83 Android resource files, and the English one has no "Chrome" left.
  - **Payment files: done (2026-12-10).** `components/autofill_payments_strings.grdp` (saving cards and IBANs: "It's saved to Jatter on this device instead. Jatter will ask you again the next time you use this IBAN"; the Touch ID and device unlock prompts: "Jatter is trying to verify it's you so it can fill in your payment info"), `components/facilitated_payments_strings.grdp` (Pix and eWallets on Android: "Pay with Pix directly in Jatter next time", "To turn off Pix in Jatter, go to your payment settings") and `components/payments_strings.grdp` (the Payment Request sheet: "Cards and addresses are from Jatter and your Google Account"). Google Pay, Google Wallet and Google Account stay. `IDS_AUTOFILL_CHROME_LOGO_ACCESSIBLE_NAME` is now "Jatter logo": it labels the logo on iOS's save-card sheet, which only Google Chrome builds show. 34 messages, every translation present (2,486 rebranded, 268 upstream's text kept). Grit for Android builds `components_strings`' Android resource files, and none of the English one's remaining "Chrome" comes from these files. `FacilitatedPaymentsPaymentMethodsViewTest.java` (Android, not built on the Mac) now expects the new text.
  - **Gemini in Chrome: done (2026-12-10).** `chrome/app/glic_strings.grdp`. Jatter turns Gemini in Chrome off (D6), and it needs a Google account in the browser, so users see these messages only if they turn it back on. Where "Chrome" means the browser it is now Jatter: "Relaunch Jatter", "Use this shortcut outside of Jatter", "…if the device is awake and Jatter is running", "Anybody with access to your Gemini apps could control your Jatter browser", "Let Jatter browse for you", "…or open it anytime from the Jatter menu", and a settings preview's sample text, "Jatter is made possible by the Chromium open source project…" (Chromium names the project). Google's names for its product stay, per section 3: "Gemini in Chrome", "Gemini Enterprise in Chrome", "Gemini on Chrome" and "Chrome auto browse"; so 17 of the 26 messages that say "Chrome" are unchanged, and one says both: "…requires you to relaunch Jatter to continue using Gemini Enterprise in Chrome". `rebrand_strings.py` has a rule for this file (`CHROME_WORD_KEEP_GEMINI`). Translators translate those names ("Gemini dans Chrome"), so for this file (`TRANSLATED_NAMES`) `rekey` rebrands a translation only if it replaces as many words as the English did and keeps as many "Chrom"; otherwise the translation stays as upstream wrote it. 9 messages, every translation present (615 rebranded, 114 upstream's text kept); the message with both names is rebranded in 11 languages, among them German and Japanese, and keeps upstream's text (which says Chrome twice) in 70, French and Spanish among them. Grit for Android builds `generated_resources`' Android resource files.
  - **Gemini's actor: done (2026-12-10).** `chrome/app/actor_strings.grdp`, the notifications for tasks Gemini does in the browser, off with Gemini in Chrome: "Go to Jatter", "Working on your Gemini App task in Jatter. Check Jatter for more updates", "Gemini completed your task, you can view it in Jatter". It gets the Gemini in Chrome rule: "Close Gemini in Chrome" and the peek view's "…, Gemini in Chrome" stay. 4 messages, every translation present (272 rebranded, 52 upstream's text kept, with the same count check).
  - **Gemini's skills: done (2026-12-10).** `chrome/app/skills_strings.grdp`, saved prompts for Gemini in Chrome, off in Jatter (D6, `SkillsEnabled`): "Sign in to Jatter", "Update your Jatter Settings to get started", "The Jatter skills gallery isn't currently supported for Gemini Enterprise…" (the gallery on the browser's skills page). With the Gemini in Chrome rule, the sidebar's "Gemini in Chrome" footer stays, and one message says both: "To use Skills, sign in to Jatter with a Google account that has Gemini in Chrome enabled", rebranded in 12 languages and upstream's text in 69. 5 messages, every translation present (306 rebranded, 99 upstream's text kept).
  - **Suggestions for Gemini in Chrome: done (2026-12-10).** `components/contextual_cueing_strings.grdp`, the settings of 1.1 in the testing config review, off in Jatter (D6): "If you select or ignore a suggestion, Jatter will adapt…", "…may still be processed for other Jatter features". Curated: the two disclosures say "Google processes page titles and URLs in a private space in the cloud" and "…in the cloud", since Google's servers do the processing (section 2); "Jatter processes…" would say Jatter does. `rekey` has a rule set for such a curation (`CHROME_TO_GOOGLE`: the English is upstream's with "Chrome" made "Google"), so they keep their translations too ("Google traite les titres des pages…"); it gave no other message a translation. 4 messages, every translation present (306 rebranded, 18 upstream's text kept).
  - **Shared tab groups: done (2026-12-10).** `components/collaboration_strings.grdp`: "Sign in to Jatter to share and join tab groups, and work together on ideas", "Jatter is out of date", "To share tab groups, update Jatter", "…open settings and turn on Allow Jatter sign-in" (the setting's name in Jatter's settings). 11 messages, every translation present (811 rebranded, 80 upstream's text kept). Four of them are written `<message name ="…"`, with a space before "=", which `rebrand_strings.py` couldn't read: `rekey`, `merge` and `check` skipped such messages in every file. Fixed; three rebranded Android messages it had skipped ("Lock Incognito tabs when you leave Jatter" and two like it), which showed English in every language, now have 214 translations.
  - **chrome://policy: done (2026-12-10).** `components/policy_strings.grdp`: "This instance of Jatter is running with command line flags manually set…", "This policy cannot be set at the Jatter profile level…", "…the Jatter browser and profile must be managed through the Admin console…". 3 messages, every translation present (225 rebranded, 18 upstream's text kept). Google's names stay, so 5 messages are unchanged: "Chrome Browser Cloud Management" (Chrome Enterprise Core's old name) and the "Chrome Webstore", which Jatter installs extensions from (`extension_urls.cc` is upstream's), now protected by the management page's rule (`CHROME_WORD_KEEP_NAMES`); and the page's own "Try Chrome Enterprise Core" banner, like the management page's promotion above. Found on the way, not changed: Jatter's strings name Google's store three ways, from M147: "Jatter Web Store" (10 messages in `generated_resources.grd`, `settings_strings.grdp`, `android_chrome_strings.grd` and `management_strings.grdp`), "Web Store" (`extensions_strings.grdp`, M147's `WEB_STORE` rule) and "Chrome Web Store" (`chromium_strings.grd`). **Suggested:** "Chrome Web Store" everywhere, its real name (section 3), since Jatter uses Google's store.
  - **Send tab to self: done (2026-12-10).** `components/send_tab_to_self_strings.grdp`: "Sent to Jatter on your iPhone", "Already sent to Jatter on your iPhone" (5 messages, 3 texts). The other device's browser is Jatter, since Jatter can't use Google's sync to reach Google Chrome. Only the "Chrome" rule (`CHROME_WORD`): the file's one "Chromium" is a placeholder example. Every translation present (213 rebranded, 30 upstream's text kept). `SendTabToSelfAndroidBridgeTest.java` and `SendTabToSelfCoordinatorTest.java` (Android, not built on the Mac) expect the new text in 13 places.
  - **Android's permission messages: done (2026-12-10).** `components/permissions/android/permissions_android_strings.grd`, the Bluetooth device chooser: "Jatter needs location access to scan for devices", "Jatter needs permission to scan for nearby devices", "Jatter is unable to turn on Bluetooth adapter". 5 messages, every translation present (380 rebranded, 25 upstream's text kept), in the file's own `translations/` folder; the placeholder examples of 6 other messages now say Jatter too (they don't change the messages' keys). Grit builds its 83 Android resource files. Found on the way, not changed: chrome://bluetooth-internals, a debugging page, has the same sentences written into its HTML (`chrome/browser/resources/bluetooth_internals/bluetooth_internals.html`), not taken from a string file.
  - **Smart tab sharing: done (2026-12-10).** `components/smart_tab_sharing.grdp`, sharing open tabs with Google Search AI Mode, shown by contextual tasks (off in Jatter, D6 section 3) and AI Mode's settings: "When on, Jatter will share relevant tabs in this window…", "Jatter will automatically send the page content and URLs of open tabs … to Google…" ("Google" stays: the data goes there, section 2). 4 messages, 3 texts, every translation present (232 rebranded, 11 upstream's text kept).
  - **Android's tab switcher: done (2026-12-10).** `chrome/android/features/tab_ui/java/strings/android_chrome_tab_ui_strings.grd`: the share sheet's title "1 link from Jatter" / "4 links from Jatter", "Get Jatter suggestions in other apps", "Jatter automatically closes inactive tabs and tab groups after 3 months". 3 messages, two of them plurals, every translation present (221 rebranded, 22 upstream's text kept), in the file's own `translations/` folder. Grit builds its Android resource files, and the English one has no "Chrome" left. Three Android tests that check the share sheet's title (`SelectableTabListEditorTest`, `TabGridDialogTest`, `TabListEditorShareActionUnitTest`) expect the new text.
  - **iOS tips: done (2026-12-10).** `ios/chrome/browser/whats_new/ui/strings/tips_strings.grdp`, What's New's tip for the Dock, with the iOS app's rules: "Move Jatter to the Dock", "Access Jatter faster by moving it to your iPhone's Home Screen Dock", "Press and hold the Jatter icon…". "Google Lens" stays. 3 messages, every translation present (216 rebranded, 27 upstream's text kept); the iOS build's What's New strings have them. Found on the way, not changed: the tip's animation (`DockingBling.json`, and `docking_promo.json` with its dark version for the Dock promo) is upstream's, and its layers are named "Chrome logo"; it likely draws Chrome's icon (not checked on screen), a matter for the branding assets.
  - **Desktop batch: done (2026-12-10).** Five files in `chrome/app/` with one or two messages each: `access_code_cast_strings.grdp` ("To cast with a code, turn on Jatter browser sync settings"), `app_management_strings.grdp` ("Open in Jatter browser"), `media_router_strings.grdp` ("To cast, give Jatter access in: System Settings > Local Network > Jatter", where macOS lists the app by name; "Your Jatter version, operating system version, Cast settings… will be submitted" in Cast feedback), `profiles_strings.grdp` ("This isn't a Google Account. Items you save to Jatter won't be available on other devices", "Sign in to Jatter") and `support_tool_strings.grdp` ("Jatter System Information" in chrome://support-tool). Curated: "ChromeOS Chrome User Logs", a collector only ChromeOS offers, stays upstream's. A `meaning` attribute in `profiles_strings.grdp` now says Jatter too, which changes that message's key ("Verify it's you"); `rekey` carried its translations. 8 messages, every translation present (533 rebranded, 115 upstream's text kept). Found on the way, not changed: `WebappActionsNotificationTest.java` (Android) expects "Open in Chrome browser", which `android_chrome_strings.grd` has said as "Open in Jatter browser" since M147.
  - **`rekey` now prefers the copy Jatter builds.** Where upstream has a message once for Google Chrome ("Chrome cannot process…") and once for other builds ("Chromium cannot process…"), both become the same Jatter message, and `rekey` used whichever copy came first in the file. It now takes the translation of the copy Jatter builds (outside `<if expr="_google_chrome">`). That changed 178 existing translations of 9 messages in `components_strings` (for example "Remove form suggestion from Jatter?", "Restart Jatter") to the other copy's wording; no other `.grd` changed.
  - **Open: English or upstream's translation.** The warning pages' 23 rebranded messages (17 for "Chrome" and the 6 "Chromium" ones above) have 1,732 of their 1,863 translations; 131 show English. 100 of those translations write the brand in Latin script but joined to a suffix or particle (Korean "Chrome에서", Assamese "Chromeত", Finnish "Chromessa", Zulu "iChrome"), where replacing the word can break grammar (Korean particles depend on the word's last sound; Finnish changes the stem); 30 have no Latin brand (left out, as in Japanese, or in the language's own script). Korean and Assamese show English for 18 of the 23 messages. D9's rule (English rather than a translation that keeps the old brand) was a pure gain for the files D9 covered, which showed English before. For files Jatter starts managing now, the same rule takes a message from translated (with "Chrome" or "Chromium") to English: 80 translations in the "Chromium" files above and 131 here. **Suggested:** for those files, keep upstream's translation where `rekey` can't rebrand it, so the page stays in the user's language and keeps the old brand there. **Decided (2026-12-10):** keep upstream's translation. `rebrand_strings.py` lists the files Jatter started managing in M159 in `MANAGED_SINCE_M159`, and `rekey` writes upstream's translation for their messages where it can't rebrand it (185 translations at first). Where every "Chrome" and "Chromium" in such a translation is a whole word, it still swaps them (`rebrand_where_clean`), so a translated product name such as "Google Password Manager" no longer keeps "Chrome" in the same sentence; otherwise the translation stays exactly as upstream wrote it, so no sentence mixes the two brands. Every message in those files now has each translation upstream had; a Korean warning page reads "…Chrome에서는 안전한 위치로 돌아갈 것을 적극 권장합니다". Files managed since M147 (D9) keep English in that case.

## Appendix: every changed message

### `chrome/app/generated_resources.grd` (75)

| Message | Now reads | Why |
|---|---|---|
| `IDS_APP_UNINSTALL_PROMPT_REMOVE_DATA_CHECKBOX_FOR_GOOGLE` | Also delete browsing data ({URL}) which may sign you out of Google.com. {LEARN_MORE} | disclosure |
| `IDS_BLOCK_REASON_DEEP_SCANNING_UPDATED` | This file might be a virus or malware. You can send it to Google to check if it's unsafe. | disclosure |
| `IDS_BLOCK_REASON_PROMPT_FOR_SCANNING_UPDATED` | This file might be a virus or malware. You can send it to Google to check if it's unsafe. | disclosure |
| `IDS_BOOKMARKS_ACCOUNT_BOOKMARKS` | In your Google Account | Google Account |
| `IDS_BOOKMARKS_MOVE_TO_ACCOUNT_DIALOG_TITLE` | Save to a folder in your Google Account? | Google Account |
| `IDS_BOOKMARK_MOVE_TO_ACCOUNT_ICON_TOOLTIP` | Save in your Google Account | Google Account |
| `IDS_CHROME_NO_LONGER_SHOW_WARNINGS_NOTIFICATION_BODY_NEW` | Help improve spam protection by sharing notification content and the site's URL with Google. Content may be reviewed by humans. | disclosure |
| `IDS_CLEAR_BROWSING_DATA_HISTORY_NOTICE` | The selected data has been removed from Jatter and synced devices. Your Google Account may have other forms of browsing history like searches and activity from other Google services at {BEGIN_LINK}myactivity.google.com{END_LINK}. | Google Account, Google services |
| `IDS_CLEAR_BROWSING_DATA_PASSWORDS_NOTICE` | We were not able to delete all passwords stored in your Google Account. Try again or visit {BEGIN_LINK}passwords.google.com{END_LINK}. | Google Account |
| `IDS_CONTENT_CONTEXT_ACCESSIBILITY_LABELS_DIALOG_TITLE` | Get image descriptions from Google? | disclosure |
| `IDS_CONTENT_CONTEXT_ACCESSIBILITY_LABELS_MENU_OPTION` | Get image descriptions from Google | disclosure |
| `IDS_CONTENT_CONTEXT_ACCESSIBILITY_LABELS_MENU_OPTION` | Get Image Descriptions from Google | disclosure |
| `IDS_CONTENT_CONTEXT_SPELLING_NO_SUGGESTIONS_FROM_GOOGLE` | No more suggestions from Google | disclosure |
| `IDS_DATA_SHARING_BLOCK_DIALOG_BODY` | {MEMBER_FULL_NAME} ({EMAIL}) will immediately lose access to the “{GROUP_NAME}” tab group, and will no longer be able to interact with you across Google services. | Google services |
| `IDS_DATA_SHARING_BLOCK_LEAVE_DIALOG_BODY` | You’ll immediately lose access to the “{GROUP_NAME}” tab group, and {BLOCKED_MEMBER_FULL_NAME} ({BLOCKED_MEMBER_EMAIL}) will no longer be able to interact with you across Google services. | Google services |
| `IDS_DOWNLOAD_BUBBLE_SUBPAGE_SUMMARY_DEEP_SCANNING_PROMPT_ENCRYPTED_ARCHIVE` | This encrypted file might be a virus or malware.{LINE_BREAK}To check if it's unsafe, you can send the file and password to Google Safe Browsing. Scans usually take a few seconds.{LINE_BREAK}To scan, add the file's password. | Google Safe Browsing |
| `IDS_DOWNLOAD_BUBBLE_SUBPAGE_SUMMARY_DEEP_SCANNING_PROMPT_UPDATED` | This file might be a virus or malware.{LINE_BREAK}You can send it to Google Safe Browsing to check if it's unsafe. Scans usually take a few seconds. | Google Safe Browsing |
| `IDS_DOWNLOAD_BUBBLE_SUBPAGE_SUMMARY_IMMEDIATE_DEEP_SCAN_IN_PROGRESS` | This file might be malware.{LINE_BREAK}Google Safe Browsing is checking if this file is unsafe — a scan usually takes a few seconds. | Google Safe Browsing |
| `IDS_EXTENSION_ASKS_IDENTITY_WHILE_SIGNED_IN_WEB_ONLY_BODY_PART_2` | You’ll also get your passwords and more from your Google Account. | Google Account |
| `IDS_EXTENSION_NTP_OVERRIDDEN_DIALOG_TITLE_BACK_TO_GOOGLE` | Change back to Google? | disclosure |
| `IDS_EXTENSION_PROMPT_WARNING_SYNCFILESYSTEM` | Store data in your Google Drive account | Google Drive |
| `IDS_EXTENSION_SEARCH_OVERRIDDEN_DIALOG_TITLE_BACK_TO_GOOGLE` | Change back to Google Search? | Google Search |
| `IDS_FEEDBACK_ATTACH_FILE_NOTE` | File will be sent to Google for debugging | disclosure |
| `IDS_FEEDBACK_FREE_TEXT_AI_LABEL` | Describe the issue in detail. Feedback will be sent to Google for human review and may be used for improving or developing Google products and services. | disclosure, Google products |
| `IDS_FEEDBACK_PRIVACY_NOTE` | Go to the {BEGIN_LINK1}Legal Help page{END_LINK1} to request content changes for legal reasons. Some account and system information may be sent to Google. We will use the information you give us to help address technical issues and to improve our services, su… | disclosure |
| `IDS_FEEDBACK_REPORT_PAGE_TITLE` | Send Feedback to Google | disclosure |
| `IDS_FEEDBACK_REPORT_PAGE_TITLE` | Send feedback to Google | disclosure |
| `IDS_FR_ENABLE_LOGGING` | Automatically send usage statistics and crash reports to Google | disclosure |
| `IDS_GOOGLE_SEARCH_BOX_MULTIMODAL_IMAGE_THUMBNAIL` | Your Google Lens selection. Press enter or backspace to delete your Google Lens selection | Google Lens |
| `IDS_IOS_DESKTOP_ADDRESS_PROMO_BUBBLE_FOOTER_DESCRIPTION_QR` | Download Jatter with this QR code, and sign in to your Google Account. | Google Account |
| `IDS_IOS_DESKTOP_LENS_PROMO_BUBBLE_TITLE_REMINDER` | Try Google Lens on your {DEVICE_TYPE} | Google Lens |
| `IDS_IOS_DESKTOP_PAYMENT_PROMO_BUBBLE_FOOTER_DESCRIPTION_QR` | Download Jatter with this QR code, and sign in to your Google Account. | Google Account |
| `IDS_LENS_SEARCH_UPLOAD_DIALOG_TITLE` | Search any image with Google Lens | Google Lens |
| `IDS_LENS_SELECTION_SUGGESTION_DEFAULT_LABEL` | Search with Google Lens | Google Lens |
| `IDS_LOOMNIBOX_FRE_LENS_PRIMARY` | Share what’s on your screen with Google Lens | Google Lens |
| `IDS_MANAGE_GOOGLE_ACCOUNT` | Manage your &Google Account | Google Account |
| `IDS_NTP_COMPOSE_ENTRYPOINT_A11Y_LABEL` | Ask AI Mode in Google Search | Google Search |
| `IDS_NTP_COMPOSE_SUGGESTIONS_INFO` | Suggestions based on your {BEGIN_LINK_GOOGLE_ACTIVITY}Google activity{END_LINK_GOOGLE_ACTIVITY} | Google activity |
| `IDS_NTP_DRIVE_DISCLAIMER_ERROR` | Couldn't connect to your Google Drive account | Google Drive |
| `IDS_NTP_MODULES_CALENDAR_SEE_MORE_ACCNAME` | See more in Google Calendar | Google Calendar |
| `IDS_NTP_MODULES_DRIVE_INFO` | You’re seeing suggested files to help you easily get back to your most recent activity in Google Drive. {BREAK} {BREAK} You can manage settings from the card menu or see more options in Customize Jatter. | Google Drive |
| `IDS_NTP_MODULES_DRIVE_MORE_ACTIONS_BUTTON_TEXT` | More actions for Google Drive Files | Google Drive |
| `IDS_NTP_MODULES_DRIVE_NAME` | Google Drive | Google Drive |
| `IDS_NTP_MODULES_DRIVE_SEE_MORE_ACCNAME` | See more in Google Drive | Google Drive |
| `IDS_NTP_MODULES_GOOGLE_CALENDAR_DISABLE_BUTTON_TEXT` | Don't show Google Calendar | Google Calendar |
| `IDS_NTP_MODULES_GOOGLE_CALENDAR_DISABLE_TOAST_MESSAGE` | You won't see Google Calendar on this page again | Google Calendar |
| `IDS_NTP_MODULES_GOOGLE_CALENDAR_INFO` | You’re seeing your calendar to help you easily navigate to your next event in Google Calendar. {BREAK} {BREAK} You can manage settings from the card menu or see more options in Customize Jatter. | Google Calendar |
| `IDS_NTP_MODULES_GOOGLE_CALENDAR_MORE_ACTIONS` | More actions for Google Calendar | Google Calendar |
| `IDS_NTP_MODULES_TASKS_INFO` | You're seeing this item based on your previous activity using Google services. You can see your data, delete it, and change your settings at {BEGIN_LINK1}myactivity.google.com{END_LINK1}. {BREAK} {BREAK} Learn about the data Google collects and why at {BEGIN_… | disclosure, Google services |
| `IDS_OMNIBOX_ASKG_LENS_ICON_IPH_ACCESSIBLE_TEXT` | Use Google Lens to ask about any text or image on the page | Google Lens |
| `IDS_OMNIBOX_EVERYWHERE_PLACEHOLDER_LENS` | Ask about your screen with {LENS_ICON}Google Lens | Google Lens |
| `IDS_PASSWORD_BUBBLES_SUBTITLE_TRUSTED_VAULT_ERROR` | Verify it's you to get it on all devices with your Google Account | Google Account |
| `IDS_PASSWORD_ERROR_DESCRIPTION_SIGN_IN` | Keep using the passwords in your Google Account | Google Account |
| `IDS_PASSWORD_ERROR_DESCRIPTION_SIGN_UP` | Keep saving passwords in your Google Account | Google Account |
| `IDS_PASSWORD_MANAGER_DESTINATION_DROPDOWN_SAVE_TO_ACCOUNT` | Save in your Google Account | Google Account |
| `IDS_PASSWORD_MANAGER_IPH_BODY_SAVE_TO_ACCOUNT` | You can save this password in your Google Account or only on this device | Google Account |
| `IDS_PROMPT_DEEP_SCANNING` | {FILE_NAME} may be dangerous. Send to Google for scanning? | disclosure |
| `IDS_PROMPT_DEEP_SCANNING_ACCESSIBLE_ALERT` | {FILE_NAME} may be dangerous. Send to Google for scanning? | disclosure |
| `IDS_READING_MODE_LANGUAGE_MENU_VOICES_UNAVAILABLE` | Some Google voices may not be available right now | Google voices |
| `IDS_SAVE_PASSWORD_FOOTER` | Passwords are saved in your Google Account so you can use them on any device | Google Account |
| `IDS_SEND_TAB_TO_SELF_SIGN_IN_PROMO_BODY` | To send links between devices, ensure both are signed in to the same Google account. | Google account |
| `IDS_SEND_TAB_TO_SELF_VERIFY_ITS_YOU_PROMO_LABEL` | To send links, verify it’s you. You can send links when you’re signed in to the same Google Account on both devices. | Google Account |
| `IDS_SIGNED_IN_WITH_SYNC_STOPPED_VIA_DASHBOARD` | Sync has been stopped via the Google Dashboard. | Google Dashboard |
| `IDS_SYNC_FULL_ACCOUNT_DATA_ENCRYPTION_BODY_CUSTOM` | Data is encrypted with your sync passphrase. This doesn’t include payment methods and addresses from Google Pay. | Google Pay |
| `IDS_SYNC_FULL_ACCOUNT_DATA_ENCRYPTION_BODY_CUSTOM_WITH_DATE` | Data was encrypted with your sync passphrase on {TIME}. This doesn’t include payment methods and addresses from Google Pay. | Google Pay |
| `IDS_SYNC_FULL_ENCRYPTION_BODY_CUSTOM` | Data is encrypted with your sync passphrase. This doesn't include payment methods and addresses from Google Pay. | Google Pay |
| `IDS_SYNC_FULL_ENCRYPTION_BODY_CUSTOM_WITH_DATE` | Data was encrypted with your sync passphrase on {TIME}. This doesn't include payment methods and addresses from Google Pay. | Google Pay |
| `IDS_SYNC_NEEDS_KEYS_FOR_PASSWORDS_ERROR_BUBBLE_VIEW_MESSAGE_2` | To use and save passwords in your Google Account, verify it's you | Google Account |
| `IDS_SYNC_RECOVERABILITY_DEGRADED_FOR_PASSWORDS_ERROR_BUBBLE_VIEW_MESSAGE_2` | To make sure you can always use the passwords in your Google Account, verify it's you | Google Account |
| `IDS_TAB_GROUP_DELETION_DIALOG_MISSING_EMAIL` | Jatter with this Google Account | Google Account |
| `IDS_TIPS_NOTIFICATIONS_GOOGLE_LENS_TITLE` | Search with Google Lens | Google Lens |
| `IDS_TUTORIAL_LENS_OVERLAY_HOMEWORK_CLICK_LENS` | Select the Google Lens button, then click and drag over a problem | Google Lens |
| `IDS_TUTORIAL_LENS_OVERLAY_HOMEWORK_INTRO_HEADER` | Get homework help with Google Lens | Google Lens |
| `IDS_UPLOAD_MOVE_TO_ACCOUNT_DIALOG_TITLE` | Save in your Google Account? | Google Account |
| `IDS_WEBAUTHN_SIGN_IN_AGAIN_DESCRIPTION` | To use passkeys saved in your Google Account | Google Account |

### `chrome/app/settings_chromium_strings.grdp` (19)

| Message | Now reads | Why |
|---|---|---|
| `IDS_SETTINGS_ACCOUNT_MANAGER_DESCRIPTION_V2` | You can manage your signed-in Google Accounts. Your Google Accounts are used for Jatter browser, Play Store, Gmail, and more. If you want to add an account for someone else, like a family member, add a new person to your {DEVICE_TYPE} instead. {LINK_BEGIN}Lea… | Google Accounts |
| `IDS_SETTINGS_ENCRYPT_ACCOUNT_DATA_WITH_PASSPHRASE_EXPLANATION_TEXT` | Only someone with your passphrase can read your encrypted data. The passphrase is not sent to or stored by Google. If you forget your passphrase or want to change this setting, you’ll need to {BEGIN_LINK}delete the Jatter data in your account{END_LINK}. | disclosure |
| `IDS_SETTINGS_ENCRYPT_ACCOUNT_DATA_WITH_PASSPHRASE_LABEL` | Use your {BEGIN_LINK}own passphrase{END_LINK} to encrypt all the Jatter data in your Google Account. Payment methods and addresses from Google Pay won’t be encrypted. Browsing history from Jatter won’t sync. | Google Account, Google Pay |
| `IDS_SETTINGS_ERROR_PASSPHRASE_USER_ERROR_DESCRIPTION` | To use and save Jatter data in your Google Account, enter your passphrase | Google Account |
| `IDS_SETTINGS_ERROR_TRUSTED_VAULT_USER_ERROR_DESCRIPTION` | To use and save Jatter data in your Google Account, verify it's you | Google Account |
| `IDS_SETTINGS_ERROR_UPGRADE_CLIENT_USER_ERROR_DESCRIPTION` | To use and save Jatter data in your Google Account, update Jatter | Google Account |
| `IDS_SETTINGS_PERSONALIZE_GOOGLE_SERVICES_DESC_WITH_LINKED_SERVICES` | To get personalization and other features, include Jatter in Web & App Activity and linked Google services | Google services |
| `IDS_SETTINGS_PERSONALIZE_GOOGLE_SERVICES_LINKED_SERVICES_DESC` | Link Jatter and other Google services for personalization and other purposes | Google services |
| `IDS_SETTINGS_PRELOAD_PAGES_EXTENDED_PRELOADING_THINGS_TO_CONSIDER_BULLET_TWO` | When a site asks to privately preload links on their page, Jatter uses Google servers. This hides your identity from the preloaded site, but Google learns what sites get preloaded. | disclosure |
| `IDS_SETTINGS_PRIVACY_GUIDE_COMPLETION_CARD_WAA_SUB_LABEL` | Choose whether to include Jatter history for more personalized experiences in Google services | Google services |
| `IDS_SETTINGS_PRIVACY_GUIDE_MSBB_FEATURE_DESCRIPTION3` | If you also save your bookmarks in your Google Account, you can track product prices in Jatter and get notified when the price drops | Google Account |
| `IDS_SETTINGS_SAFEBROWSING_ENHANCED_BULLET_TWO` | Keeps you safe on Jatter and may be used to improve your security in other Google apps when you are signed in | Google apps |
| `IDS_SETTINGS_SAFEBROWSING_ENHANCED_WHEN_ON_BULLET_ONE` | Warns you about dangerous sites, even ones Google didn't know about before, by analyzing more data from sites than standard protection. You can choose to skip Jatter warnings. | claim |
| `IDS_SETTINGS_SIGNIN_ALLOWED_DESC` | By turning this off, you can sign in to Google sites like Gmail without signing in to Jatter | Google sites |
| `IDS_SETTINGS_SIGNIN_CHROME_SIGNIN_OPTIONS_DESC` | When signing into Google services like Gmail or Youtube with {USER_EMAIL}, you can automatically sign in to Jatter with the same account | Google services |
| `IDS_SETTINGS_SIGNIN_CHROME_SIGNIN_OPTIONS_TITLE` | Sign in to Jatter when you sign in to other Google services | Google services |
| `IDS_SETTINGS_SITE_DATA_PAGE_CLEAR_ON_EXIT_WITH_EXCEPTION_RADIO_SUBLABEL` | Sites will probably work as expected. You'll be signed out of most sites when you close all Jatter windows, except your Google Account if you're signed in to Jatter. | Google Account |
| `IDS_SETTINGS_SPELLING_PREF_DESC` | To fix spelling errors, Jatter sends the text you type in text fields to Google | disclosure |
| `IDS_SETTINGS_SYNC_SKILLS_SEPARATE_INFORMATION` | AI innovations like skills are saved to your Google Account and managed separately from Jatter sync | Google Account |

### `chrome/app/settings_strings.grdp` (82)

| Message | Now reads | Why |
|---|---|---|
| `IDS_AUTOFILL_EDIT_SERVER_CREDIT_CARD` | Edit in Google Pay | Google Pay |
| `IDS_AUTOFILL_EDIT_SERVER_CREDIT_CARD_IN_WALLET` | Edit in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_MANAGE_PASSKEYS_SUB_TITLE_MAC` | These passkeys are only saved on this device. They aren't saved to your Google Account. | Google Account |
| `IDS_AUTOFILL_MANAGE_PASSKEYS_SUB_TITLE_WIN` | These passkeys are saved to Windows Hello on this computer. They aren't saved to your Google Account. | Google Account |
| `IDS_AUTOFILL_VIRTUAL_CARD_UNENROLL_DIALOG_LABEL` | You will no longer be able to use your virtual card with Google Pay. {BEGIN_LINK}Learn about virtual cards{END_LINK} | Google Pay |
| `IDS_SETTINGS_ACCESSIBLE_IMAGE_LABELS_SUBTITLE` | If an image doesn’t have a useful description, Jatter will try to provide one for you. To create descriptions, images are sent to Google. | disclosure |
| `IDS_SETTINGS_ACCESSIBLE_IMAGE_LABELS_TITLE` | Get image descriptions from Google | disclosure |
| `IDS_SETTINGS_ACCOUNT_BODY` | When on, data is saved in your Google Account and can be used on all your devices. When off, data is saved only to this device. | Google Account |
| `IDS_SETTINGS_ACCOUNT_BODY_CHROMEOS` | When on, data is saved in your Google Account and can be used on all your devices. When off, data is saved only to this device. For ChromeOS sync options, go to {LINK_BEGIN}ChromeOS settings{LINK_END}. | Google Account |
| `IDS_SETTINGS_ACCOUNT_DATATYPES_HEADING` | In your Google Account | Google Account |
| `IDS_SETTINGS_ADVANCED_PROTECTION_PROGRAM_DESC` | Provides Google’s strongest account security for people at risk of targeted attacks | claim |
| `IDS_SETTINGS_AI_PAGE_MAIN_SUBLABEL_2` | When you use these features, relevant data is sent to Google in order to create AI experiences | disclosure |
| `IDS_SETTINGS_AI_PAGE_MAIN_SUBLABEL_3` | Data sent to Google may be seen by human reviewers to improve Jatter AI’s technology | disclosure |
| `IDS_SETTINGS_AI_SUBPAGE_SUBLABEL_REVIEWERS` | Data sent to Google may be seen by human reviewers to improve this feature | disclosure |
| `IDS_SETTINGS_CAPTIONS_ENABLE_LIVE_TRANSLATE_SUBTITLE` | Automatically translates live captions. Captions are sent to Google for translation. | disclosure |
| `IDS_SETTINGS_CHANGE_PICTURE_PROFILE_PHOTO` | Google Profile photo | Google Profile |
| `IDS_SETTINGS_CHROME_SIGNIN_OPTION_SAVED_TOAST_LABEL` | Choice saved. Your choice will apply when you sign in to other Google services. | Google services |
| `IDS_SETTINGS_CLEAR_BROWSING_DATA_WITH_SYNC` | To delete browsing data from this device only, while keeping it in your Google Account, {BEGIN_LINK}sign out{END_LINK}. | Google Account |
| `IDS_SETTINGS_CLEAR_BROWSING_DATA_WITH_SYNC_ERROR` | To delete browsing data from all of your synced devices and your Google Account, {BEGIN_LINK}visit sync settings{END_LINK}. | Google Account |
| `IDS_SETTINGS_CLEAR_BROWSING_DATA_WITH_SYNC_PASSPHRASE_ERROR` | To delete browsing data from all of your synced devices and your Google Account, {BEGIN_LINK}enter your passphrase{END_LINK}. | Google Account |
| `IDS_SETTINGS_CLEAR_BROWSING_DATA_WITH_SYNC_PAUSED` | To delete browsing data from all of your synced devices and your Google Account, {BEGIN_LINK}sign in{END_LINK}. | Google Account |
| `IDS_SETTINGS_CLEAR_GOOGLE_SEARCH_HISTORY_GOOGLE_DSE` | {BEGIN_LINK_SEARCH}Search history{END_LINK_SEARCH} and {BEGIN_LINK_GOOGLE}other forms of activity{END_LINK_GOOGLE} may be saved in your Google Account when you're signed in. You can delete them anytime. | Google Account |
| `IDS_SETTINGS_CLEAR_GOOGLE_SEARCH_HISTORY_NON_GOOGLE_DSE` | {BEGIN_LINK_GOOGLE}Other forms of activity{END_LINK_GOOGLE} may be saved in your Google Account when you're signed in. You can delete them anytime. | Google Account |
| `IDS_SETTINGS_COMPOSE_CONSIDER_DATA` | When you get writing help, the page’s URL, content, and your text are sent to Google. Don’t enter personal info (like medical or financial details) | disclosure |
| `IDS_SETTINGS_ENCRYPT_WITH_SYNC_PASSPHRASE_LABEL` | Encrypt synced data with your own {BEGIN_LINK}sync passphrase{END_LINK}. Payment methods and addresses from Google Pay won’t be encrypted. Browsing history from Jatter won’t sync. | Google Pay |
| `IDS_SETTINGS_GOOGLE_PAYMENTS` | Google Pay | Google Pay |
| `IDS_SETTINGS_GOOGLE_SEARCH_AI_MODE_WORKSPACE_SUBLABEL` | Manage the connection between Search services and Google Workspace apps, like Google Drive | Google Drive, Google Workspace |
| `IDS_SETTINGS_GOOGLE_WALLET` | Google Wallet | Google Wallet |
| `IDS_SETTINGS_HOME_ADDRESS_REMOVE_CONFIRMATION_DIALOG_NOTICE` | Your home address can help you get things done across Google services, like more relevant Search results and directions in Google Maps. You can edit or delete your address in your {BEGIN_LINK}Google Account{END_LINK} {USERNAME}. | Google Account, Google Maps, Google services |
| `IDS_SETTINGS_HOME_AND_WORK_ADDRESS_EDIT` | Edit in Google Account | Google Account |
| `IDS_SETTINGS_LANGUAGES_DICTIONARY_DOWNLOAD_FAILED_HELP` | Please check with your network administrator to make sure that the firewall is not blocking downloads from Google servers. | disclosure |
| `IDS_SETTINGS_LANGUAGES_OFFER_TO_ENABLE_TRANSLATE` | Use Google Translate | Google Translate |
| `IDS_SETTINGS_LANGUAGES_OFFER_TO_ENABLE_TRANSLATE_SUBLABEL` | When on, Google Translate will offer to translate sites into your preferred language. It can also automatically translate sites. | Google Translate |
| `IDS_SETTINGS_LANGUAGES_OFFER_TO_ENABLE_TRANSLATE_SUBLABEL_WITH_PDF` | When on, Google Translate will offer to translate sites and PDFs into your preferred language. It can also automatically translate sites. | Google Translate |
| `IDS_SETTINGS_LANGUAGES_SPELL_CHECK_ENHANCED_DESCRIPTION` | Uses the same spell checker that’s used in Google search. Text you type in the browser is sent to Google. | disclosure, Google search |
| `IDS_SETTINGS_MANAGE_GOOGLE_ACCOUNT` | Manage your Google Account | Google Account |
| `IDS_SETTINGS_MANAGE_GOOGLE_ACCOUNT` | Manage Your Google Account | Google Account |
| `IDS_SETTINGS_NAME_EMAIL_ADDRESS_REMOVE_CONFIRMATION_DIALOG_NOTICE` | You can edit your name in your {BEGIN_LINK}Google Account{END_LINK} {USERNAME} | Google Account |
| `IDS_SETTINGS_PASSPHRASE_EXPLANATION_TEXT` | Only someone with your passphrase can read your encrypted data. The passphrase is not sent to or stored by Google. If you forget your passphrase or want to change this setting, you'll need to {BEGIN_LINK}reset sync{END_LINK}. | disclosure |
| `IDS_SETTINGS_PASSWORDS_LEAK_DETECTION_SIGNED_OUT_ENABLED_DESC` | When you sign in to your Google Account, this feature is turned on. | Google Account |
| `IDS_SETTINGS_PASSWORD_CHANGE_CONTENT` | Content from this site, including its URL, is sent to Google and may be seen by human reviewers to improve this feature | disclosure |
| `IDS_SETTINGS_PAYMENTS_MANAGE_LOYALTY_CARDS_AND_PAYMENT_METHODS` | Visit Google Wallet to add or manage {BEGIN_LINK_LOYALTY_CARDS}loyalty cards{END_LINK_LOYALTY_CARDS} or Google Pay {BEGIN_LINK_PAYMENT_METHODS}payment methods{END_LINK_PAYMENT_METHODS} | Google Pay, Google Wallet |
| `IDS_SETTINGS_PAYMENTS_MANAGE_LOYALTY_CARDS_AND_PAYMENT_METHODS_WITH_OFFERS` | Visit Google Wallet to add or manage {BEGIN_LINK_PAYMENT_METHODS}payment methods{END_LINK_PAYMENT_METHODS} and {BEGIN_LINK_PASSES}passes{END_LINK_PASSES} like loyalty cards, IDs, and offers | Google Wallet |
| `IDS_SETTINGS_PAYMENTS_MANAGE_PAYMENT_METHODS_AND_PASSES` | Visit Google Wallet to add or manage {BEGIN_LINK_PAYMENT_METHODS}payment methods{END_LINK_PAYMENT_METHODS} and {BEGIN_LINK_PASSES}passes{END_LINK_PASSES} | Google Wallet |
| `IDS_SETTINGS_PAYMENTS_MANAGE_WALLET_DATA` | Visit Google Wallet to control your {BEGIN_LINK1}data and privacy preferences{END_LINK1} or manage {BEGIN_LINK2}payment methods{END_LINK2} and {BEGIN_LINK3}passes{END_LINK3} like loyalty cards | Google Wallet |
| `IDS_SETTINGS_PAYMENTS_MANAGE_WALLET_DATA_AND_PASSES` | Visit Google Wallet to control {BEGIN_LINK1}data and privacy preferences{END_LINK1} or manage {BEGIN_LINK2}payment methods{END_LINK2} and {BEGIN_LINK3}passes{END_LINK3} | Google Wallet |
| `IDS_SETTINGS_PAYMENTS_MANAGE_WALLET_DATA_WITH_OFFERS` | Visit Google Wallet to control {BEGIN_LINK1}data and privacy preferences{END_LINK1} or manage {BEGIN_LINK2}payment methods{END_LINK2} and {BEGIN_LINK3}passes{END_LINK3} like loyalty cards, IDs, and offers | Google Wallet |
| `IDS_SETTINGS_PERSONALIZE_GOOGLE_SERVICES_LINKED_SERVICES_TITLE` | Linked Google services | Google services |
| `IDS_SETTINGS_PERSONALIZE_GOOGLE_SERVICES_TITLE_V2` | Control how browsing history is used with your other data across Google services | Google services |
| `IDS_SETTINGS_PRELOAD_PAGES_EXTENDED_PRELOADING_SUMMARY` | More pages are preloaded. Pages may be preloaded through Google servers when requested by other sites. | disclosure |
| `IDS_SETTINGS_PRIVACY_GUIDE_HISTORY_SYNC_FEATURE_DESCRIPTION2` | If Google is also your default search engine, you'll see better, contextually relevant suggestions | claim |
| `IDS_SETTINGS_PRIVACY_GUIDE_HISTORY_SYNC_PRIVACY_DESCRIPTION1` | The URLs you visit are saved to your Google Account | Google Account |
| `IDS_SETTINGS_PRIVACY_GUIDE_MSBB_PRIVACY_DESCRIPTION1` | URLs you visit are sent to Google to predict what sites you might visit next and to show you additional info about the page you're visiting | disclosure |
| `IDS_SETTINGS_PRIVACY_GUIDE_SAFE_BROWSING_CARD_ENHANCED_PROTECTION_PRIVACY_DESCRIPTION3` | Temporarily links this data to your Google Account when you're signed in, to protect you across Google apps | Google Account, Google apps |
| `IDS_SETTINGS_PRIVACY_GUIDE_SAFE_BROWSING_CARD_STANDARD_PROTECTION_FEATURE_DESCRIPTION2_PROXY` | Sends an obfuscated portion of the URL to Google through a privacy server that hides your IP address | disclosure |
| `IDS_SETTINGS_PRIVACY_GUIDE_SAFE_BROWSING_CARD_STANDARD_PROTECTION_PRIVACY_DESCRIPTION1_PROXY` | If a site tries to steal your password, or when you download a harmful file, Jatter may also send URLs, including bits of page content, to Google | disclosure |
| `IDS_SETTINGS_RELATED_SERVICES_TITLE` | Related Google services | Google services |
| `IDS_SETTINGS_REMOTE_PAYMENT_METHODS_LINK_LABEL` | Your payment methods in Google Pay | Google Pay |
| `IDS_SETTINGS_REMOTE_PAYMENT_METHODS_WALLET_LINK_LABEL` | Your payment methods in Google Wallet | Google Wallet |
| `IDS_SETTINGS_REMOTE_WALLET_PASSES_LINK_LABEL` | Your Google Wallet passes | Google Wallet |
| `IDS_SETTINGS_SAFEBROWSING_ENABLEPROTECTION_DESC` | Sends URLs of some pages you visit to Google, when your security is at risk | disclosure |
| `IDS_SETTINGS_SAFEBROWSING_ENABLE_REPORTING_DESC` | Sends URLs of some pages you visit, limited system information, and some page content to Google, to help discover new threats and protect everyone on the web. | disclosure |
| `IDS_SETTINGS_SAFEBROWSING_ENHANCED_BULLET_FIVE` | Sends URLs to Safe Browsing to check them. Also sends a small sample of pages, downloads, extension activity, and system information to help discover new threats. Temporarily links this data to your Google Account when you're signed in, to protect you across … | Google Account, Google apps |
| `IDS_SETTINGS_SAFEBROWSING_ENHANCED_DESC_UPDATED` | Real-time, AI-powered protection against dangerous sites, downloads, and extensions that's based on your browsing data getting sent to Google | disclosure |
| `IDS_SETTINGS_SAFEBROWSING_ENHANCED_THINGS_TO_CONSIDER_BULLET_ONE` | Sends the URLs of sites you visit and a small sample of page content, downloads, extension activity, and system information to Google Safe Browsing to check if they're harmful. | Google Safe Browsing |
| `IDS_SETTINGS_SAFEBROWSING_ENHANCED_THINGS_TO_CONSIDER_BULLET_TWO` | When you're signed in, this data is linked to your Google Account to protect you across Google services, for example increasing protection in Gmail after a security incident. | Google Account, Google services |
| `IDS_SETTINGS_SAFEBROWSING_ENHANCED_WHEN_ON_BULLET_THREE` | When you're signed in, protects you across Google services. | Google services |
| `IDS_SETTINGS_SAFEBROWSING_NONE_DESC` | Does not protect you against dangerous websites, downloads, and extensions. Your Safe Browsing settings in other Google products won't be affected. | Google products |
| `IDS_SETTINGS_SAFEBROWSING_STANDARD_BULLET_TWO_PROXY` | Sends an obfuscated portion of the URL to Google through a privacy server that hides your IP address. If a site tries to steal your password, or when you download a harmful file, Jatter may also send URLs, including bits of page content, to Google. | disclosure |
| `IDS_SETTINGS_SAFEBROWSING_STANDARD_DESC` | Protects against sites, downloads, and extensions that are known to be dangerous. If a page does something suspicious, URLs and bits of page content are sent to Google Safe Browsing. | Google Safe Browsing |
| `IDS_SETTINGS_SAFEBROWSING_STANDARD_DESC_PROXY` | Protects against sites, downloads, and extensions that are known to be dangerous. When you visit a site, Jatter sends an obfuscated portion of the URL to Google through a privacy server that hides your IP address. If a site does something suspicious, full URL… | disclosure |
| `IDS_SETTINGS_SAFETY_HUB_PASSWORD_CHECK_SUBHEADER_SIGN_IN` | To check for compromised passwords, sign in to your Google Account | Google Account |
| `IDS_SETTINGS_SKILLS_THINGS_TO_CONSIDER_BULLET_ONE` | Tab titles and URLs are sent to Google when you use skill | disclosure |
| `IDS_SETTINGS_SKILLS_THINGS_TO_CONSIDER_BULLET_TWO` | Skills are saved to your Google Account | Google Account |
| `IDS_SETTINGS_SYNC_DISCONNECT_AND_SIGN_OUT_EXPLANATION` | This will sign you out of your Google Accounts. Your bookmarks, history, passwords, and more will no longer be synced. | Google Accounts |
| `IDS_SETTINGS_SYNC_DISCONNECT_AND_SIGN_OUT_EXPLANATION_SUPERVISED_PROFILE` | This will sign you out of your Google Accounts. Your parent's choices won't be able to keep you safer online. Your bookmarks, history, passwords, and more will no longer be synced. | Google Accounts |
| `IDS_SETTINGS_SYNC_DISCONNECT_EXPLANATION` | Changes to your bookmarks, history, passwords, and other settings will no longer be synced to your Google Account. However, your existing data will remain stored in your Google Account and can be managed on {BEGIN_LINK}Google Dashboard{END_LINK}. | Google Account, Google Dashboard |
| `IDS_SETTINGS_TRANSLATE_PAGE_TITLE` | Google Translate | Google Translate |
| `IDS_SETTINGS_WALLETABLE_PASS_DETECTION_TOGGLE_LABEL` | Save info to Google Wallet from pages you view | Google Wallet |
| `IDS_SETTINGS_WALLETABLE_PASS_DETECTION_TO_CONSIDER_DATA_STORAGE` | Your info is available in Google Wallet on any signed-in device | Google Wallet |
| `IDS_SETTINGS_WALLETABLE_PASS_DETECTION_TO_CONSIDER_DATA_USAGE` | To offer suggestions and improve this feature, the URL and full page content of the site you visit are shared with Google | disclosure |
| `IDS_SETTINGS_WORK_ADDRESS_REMOVE_CONFIRMATION_DIALOG_NOTICE` | Your work address can help you get things done across Google services, like more relevant Search results and directions in Google Maps. You can edit or delete your address in your {BEGIN_LINK}Google Account{END_LINK} {USERNAME}. | Google Account, Google Maps, Google services |

### `chrome/app/shared_settings_strings.grdp` (2)

| Message | Now reads | Why |
|---|---|---|
| `IDS_SETTINGS_NON_PERSONALIZED_SERVICES_SECTION_LABEL` | Other Google services | Google services |
| `IDS_SETTINGS_SYNC_SYNC_AND_NON_PERSONALIZED_SERVICES` | Sync and Google services | Google services |

### `chrome/browser/ui/android/strings/android_chrome_strings.grd` (127)

| Message | Now reads | Why |
|---|---|---|
| `IDS_ACCESSIBILITY_ACCOUNT_MANAGEMENT_ROW_ACCOUNT_ERROR` | Google Account error | Google Account |
| `IDS_ACCESSIBILITY_BTN_LENS_CAMERA` | Search with your camera using Google Lens | Google Lens |
| `IDS_ACCESSIBILITY_OMNIBOX_DRIVE_CONSENT_DIALOG` | Consent to connect Google Workspace to Search services | Google Workspace |
| `IDS_ACCESSIBILITY_TOOLBAR_BTN_IDENTITY_DISC_ERROR_WITH_NAME` | Signed in as {USER_NAME}. Google Account error. Opens settings. | Google Account |
| `IDS_ACCESSIBILITY_TOOLBAR_BTN_IDENTITY_DISC_ERROR_WITH_NAME_AND_EMAIL` | Signed in as {USER_NAME}. {USER_EMAIL}. Google Account error. Opens settings. | Google Account |
| `IDS_ACCESS_LOSS_UPDATE_GMS_TITLE` | Update Google Play services | Google Play |
| `IDS_ACCOUNT_BOOKMARKS_SECTION_HEADER` | In your Google Account | Google Account |
| `IDS_ACCOUNT_MANAGEMENT_TITLE` | Signed in to Google as | disclosure |
| `IDS_ACCOUNT_SEARCH_AI_MODE_CONNECTED_APPS_SUMMARY` | Manage the connection between search services and Google Workspace apps, like Google Drive | Google Drive, Google Workspace |
| `IDS_ACCOUNT_SECTION_FOOTER` | When on, use and save data in your Google Account. When off, data is saved only to this device. | Google Account |
| `IDS_ACCOUNT_SECTION_HEADER` | In your Google Account | Google Account |
| `IDS_ACCOUNT_SECTION_PAYMENTS_AND_INFO_TOGGLE` | Payment methods and other info from Google Wallet | Google Wallet |
| `IDS_ANDROID_APP_HISTORY_OPEN_FULL_OTHER_FORMS` | Some of your history might not show up here. To see all your Jatter history, open full Jatter history. Also, your Google Account may have other forms of browsing history at {BEGIN_LINK}myactivity.google.com{END_LINK}. | Google Account |
| `IDS_ANDROID_HISTORY_FROM_OTHER_APPS_OTHER_FORMS_OF_HISTORY` | You may see the history from other apps that open links in Jatter. Your Google Account may have other forms of browsing history at {BEGIN_LINK}myactivity.google.com{END_LINK}. | Google Account |
| `IDS_ANDROID_HISTORY_OTHER_FORMS_OF_HISTORY` | Your Google Account may have other forms of browsing history at {BEGIN_LINK}myactivity.google.com{END_LINK}. | Google Account |
| `IDS_AUTOFILL_CREDIT_CARD_EDITOR_VIRTUAL_CARD_UNENROLL_DIALOG_MESSAGE` | You’ll no longer be able to use your virtual card with Google Pay. {BEGIN_LINK1}Learn more about virtual cards{END_LINK1} | Google Pay |
| `IDS_AUTOFILL_DELETE_SAVED_CVCS_IN_WALLET_CONFIRMATION_DIALOG_MESSAGE` | All security codes saved on your device and in Google Wallet will be deleted | Google Wallet |
| `IDS_AUTOFILL_VIRTUAL_CARD_ENROLLMENT_DIALOG_EDUCATION_TEXT_V2` | A virtual card number will be filled when you check out with this card to protect your actual details. Manage in Google Wallet. {BEGIN_LINK1}Learn more about virtual cards{END_LINK1} | Google Wallet |
| `IDS_BATCH_UPLOAD_CARD_DESCRIPTION_BOOKMARK` | {BOOKMARKS_COUNT, plural, =1 {1 bookmark is saved only to this device. To use it on your other devices, save it in your Google Account.} other {# bookmarks are saved only to this device. To use them on your other devices, save them in your Google Account.}} | Google Account |
| `IDS_BATCH_UPLOAD_CARD_DESCRIPTION_BOOKMARK_AND_OTHER` | {BOOKMARKS_COUNT, plural, =1 {1 bookmark and other items are saved only to this device. To use them on your other devices, save them in your Google Account.} other {# bookmarks and other items are saved only to this device. To use them on your other devices, … | Google Account |
| `IDS_BATCH_UPLOAD_CARD_DESCRIPTION_OTHER` | {ITEMS_COUNT, plural, =1 {1 item is saved only to this device. To use it on your other devices, save it in your Google Account.} other {# items are saved only to this device. To use them on your other devices, save them in your Google Account.}} | Google Account |
| `IDS_BATCH_UPLOAD_CARD_DESCRIPTION_PASSWORD` | {PASSWORDS_COUNT, plural, =1 {1 password is saved only to this device. To use it on your other devices, save it in your Google Account.} other {# passwords are saved only to this device. To use them on your other devices, save them in your Google Account.}} | Google Account |
| `IDS_BATCH_UPLOAD_CARD_DESCRIPTION_PASSWORD_AND_OTHER` | {PASSWORDS_COUNT, plural, =1 {1 password and other items are saved only to this device. To use them on your other devices, save them in your Google Account.} other {# passwords and other items are saved only to this device. To use them on your other devices, … | Google Account |
| `IDS_BATCH_UPLOAD_DIALOG_DESCRIPTION` | You can choose what data to save in your Google Account, {ACCOUNT_EMAIL}.\nYou can also view and manage these items in your bookmarks, reading list, or password manager. | Google Account |
| `IDS_BATCH_UPLOAD_DIALOG_DESCRIPTION_NON_DISPLAYABLE_PROFILE_DATA` | You can choose what data to save in your Google Account.\nYou can also view and manage these items in your bookmarks, reading list, or password manager. | Google Account |
| `IDS_BATCH_UPLOAD_DIALOG_TITLE` | Save data in your Google Account | Google Account |
| `IDS_BATCH_UPLOAD_SAVED_SNACKBAR_MESSAGE` | {ITEMS_COUNT, plural, =1 {Item saved in your Google Account, {ACCOUNT_EMAIL}.} other {Items saved in your Google Account, {ACCOUNT_EMAIL}.}} | Google Account |
| `IDS_CLEAR_BROWSING_DATA_HISTORY_DIALOG_DATA_TEXT` | The selected data has been removed from Jatter and your synced devices. Your Google account may have other forms of browsing history like searches and activity from other Google Services at {BEGIN_LINK}myactivity.google.com{END_LINK}. | Google account, Google services |
| `IDS_CLEAR_BROWSING_DATA_MANAGE_OTHER_GOOGLE_DATA_EXPANDABLE_TITLE` | Manage other Google data | claim |
| `IDS_COLLABORATION_BLOCK_LEAVE_DIALOG_BODY` | You’ll immediately lose access to the “{GROUP_NAME}” tab group, and {BLOCKED_MEMBER_FULL_NAME} ({BLOCKED_MEMBER_EMAIL}) will no longer be able to interact with you across Google Services. | Google services |
| `IDS_CONTEXTMENU_SEARCH_IMAGE_WITH_GOOGLE_LENS` | Search image with Google Lens | Google Lens |
| `IDS_CONTEXTMENU_SEARCH_TAB_WITH_GOOGLE_LENS` | Search tab with Google Lens {BEGIN_NEW}New{END_NEW} | Google Lens |
| `IDS_CONTEXTMENU_SHOP_IMAGE_WITH_GOOGLE_LENS` | Shop image with Google Lens | Google Lens |
| `IDS_CONTEXTMENU_TRANSLATE_IMAGE_WITH_GOOGLE_LENS` | Translate image with Google Lens | Google Lens |
| `IDS_CONTEXTUAL_SEARCH_PROMO_TITLE` | Include surrounding text in Google searches? | claim |
| `IDS_CONTEXTUAL_SEARCH_SEE_BETTER_RESULTS_TITLE` | Include surrounding text in Google searches | claim |
| `IDS_CSV_DOWNLOAD_DIALOG_NO_GMS_PARAGRAPH1` | To keep access to your passwords, export them now and then import them to your preferred password manager. Password Manager stopped working because Google Play services isn’t available. | Google Play |
| `IDS_CSV_DOWNLOAD_DIALOG_WITH_GMS_PARAGRAPH1` | To keep access to your passwords, export them now, update Google Play Services, and then import them back to Password Manager. {BEGIN_LINK}See full instructions{END_LINK}. | Google Play |
| `IDS_CUSTOM_TAB_AMP_PUBLISHER_URL` | From {PUBLISHER_ORIGIN} – {BEGIN_DEEMPHASIZED}delivered by Google{END_DEEMPHASIZED} | disclosure |
| `IDS_DEFAULT_GOOGLE_ACCOUNT_USERNAME` | Google Account user | Google Account |
| `IDS_DEVICE_LOCK_EXISTING_LOCK_DESCRIPTION_FOR_SIGNIN` | Your profile lock keeps your info secure in the car, including passwords, payments, and more saved in your Google Account. | Google Account |
| `IDS_FEED_MANAGE_ACTIVITY_DESCRIPTION` | Control your Google Account data | Google Account |
| `IDS_GOOGLE_BOTTOM_BAR_HOME_BUTTON_DESCRIPTION` | Go to Google App Home | Google App |
| `IDS_GOOGLE_BOTTOM_BAR_SEARCHBOX_MIC_BUTTON_DESCRIPTION` | Go to Google App Voice Search | Google App |
| `IDS_GOOGLE_BOTTOM_BAR_SEARCHBOX_SUPER_G_BUTTON_DESCRIPTION` | Go to Google App Home | Google App |
| `IDS_IDENTITY_ERROR_CARD_AUTH_ERROR` | To use and save Jatter data in your Google Account, verify it’s you | Google Account |
| `IDS_IDENTITY_ERROR_CARD_CLIENT_OUT_OF_DATE` | To use and save Jatter data in your Google Account, update Jatter | Google Account |
| `IDS_IDENTITY_ERROR_CARD_PASSPHRASE_REQUIRED` | To use and save Jatter data in your Google Account, enter your passphrase | Google Account |
| `IDS_IDENTITY_ERROR_CARD_SYNC_RECOVERABILITY_DEGRADED_FOR_EVERYTHING` | To use and save Jatter data in your Google Account, verify it’s you | Google Account |
| `IDS_IDENTITY_ERROR_CARD_SYNC_RECOVERABILITY_DEGRADED_FOR_PASSWORDS` | To make sure you can always use the passwords in your Google Account, verify it’s you | Google Account |
| `IDS_IDENTITY_ERROR_CARD_SYNC_RETRIEVE_KEYS_FOR_EVERYTHING` | To use and save Jatter data in your Google Account, verify it’s you | Google Account |
| `IDS_IDENTITY_ERROR_CARD_SYNC_RETRIEVE_KEYS_FOR_PASSWORDS` | To use and save passwords in your Google Account, verify it’s you | Google Account |
| `IDS_IDENTITY_ERROR_MESSAGE_BODY` | Keep using the Jatter data in your Google Account | Google Account |
| `IDS_IDENTITY_ERROR_MESSAGE_BODY_SYNC_RECOVERABILITY_DEGRADED_FOR_EVERYTHING` | Make sure you can always use the Jatter data in your Google Account | Google Account |
| `IDS_IDENTITY_ERROR_MESSAGE_BODY_SYNC_RECOVERABILITY_DEGRADED_FOR_PASSWORDS` | Make sure you can always use the passwords in your Google Account | Google Account |
| `IDS_IDENTITY_ERROR_MESSAGE_BODY_SYNC_RETRIEVE_KEYS_FOR_PASSWORDS` | Keep using the passwords in your Google Account | Google Account |
| `IDS_IMAGE_DESCRIPTIONS_DIALOG_CONTENT` | Images are sent to Google to improve descriptions for you. | disclosure |
| `IDS_IMAGE_DESCRIPTIONS_SETTINGS_TOGGLE_CONTENT` | Some images are sent to Google to improve descriptions for you | disclosure |
| `IDS_IPH_IDENTITY_DISC_ACCESSIBILITY_TEXT` | To manage your Google account, tap the "Manage account" button | Google account |
| `IDS_LANGUAGES_SEND_TRANSLATE_SWITCH` | Offer to send pages in other languages to Google Translate | Google Translate |
| `IDS_LIGHTWEIGHT_FRE_ASSOCIATED_APP_TOS` | {APP_NAME} will open in Jatter. By continuing, you agree to the {BEGIN_LINK1}Google Terms of Service{END_LINK1}, and the {BEGIN_LINK2}Jatter and ChromeOS Additional Terms of Service{END_LINK2}. | disclosure, Google Maps |
| `IDS_LIGHTWEIGHT_FRE_ASSOCIATED_APP_TOS_AND_PRIVACY_CHILD_ACCOUNT` | {APP_NAME} will open in Jatter. By continuing, you agree to the {BEGIN_LINK1}Google Terms of Service{END_LINK1}, and the {BEGIN_LINK2}Jatter and ChromeOS Additional Terms of Service{END_LINK2}. The {BEGIN_LINK3}Privacy Policy{END_LINK3} also applies. | disclosure, Google Maps |
| `IDS_MANAGE_YOUR_GOOGLE_ACCOUNT` | Manage your Google Account | Google Account |
| `IDS_MENU_SEARCH_TAB_WITH_GOOGLE_LENS` | Search tab with Google Lens | Google Lens |
| `IDS_MENU_SETTINGS_ACCOUNT_ERROR` | Settings, Google Account error | Google Account |
| `IDS_MY_ACTIVITY_LINK_OUT_DESCRIPTION` | Manage in your Google Account | Google Account |
| `IDS_NOTIFICATION_PROVISIONALLY_UNSUBSCRIBED_BODY_NEW` | Help improve spam protection by sharing notification content and the site's URL with Google. Content may be reviewed by humans. | disclosure |
| `IDS_NTP_DISCOVER_OFF_BRANDED` | Discover by Google - off | disclosure |
| `IDS_PASSWORDS_LEAK_DETECTION_SWITCH_SUMMARY` | When you use a password, Jatter warns you if it has been published online. When doing this, your passwords and usernames are encrypted, so they can’t be read by anyone, including Google. | disclosure |
| `IDS_PERSONALIZED_GOOGLE_SERVICES_LINKED_SERVICES_SUMMARY` | Link Jatter and other Google Services for personalization and other purposes | Google services |
| `IDS_PERSONALIZED_GOOGLE_SERVICES_LINKED_SERVICES_TITLE` | Linked Google Services | Google services |
| `IDS_PERSONALIZED_GOOGLE_SERVICES_SUMMARY` | To get the most personalized experience, include Jatter in Web & App Activity and linked Google Services | Google services |
| `IDS_PREFS_GOOGLE_SERVICES` | Google Services | Google services |
| `IDS_PREFS_SECTION_ACCOUNT_AND_GOOGLE_SERVICES` | You and Google | disclosure |
| `IDS_PRELOAD_PAGES_EXTENDED_PRELOADING_BULLET_FOUR` | Because the preloaded pages are encrypted, Google will not learn anything about the preloaded page content. Google servers will learn which sites are privately preloaded. This information is only used to preload the pages, and is not linked to other informati… | disclosure, Google Account |
| `IDS_PRELOAD_PAGES_EXTENDED_PRELOADING_BULLET_THREE` | When a site or app asks to privately preload links on their page, Jatter encrypts and preloads pages through Google servers without cookies. This hides your identity from the preloaded site. | disclosure |
| `IDS_PRELOAD_PAGES_EXTENDED_PRELOADING_SUMMARY` | More pages are preloaded. Pages may be preloaded through Google servers when requested by other sites or apps. | disclosure |
| `IDS_PRELOAD_PAGES_STANDARD_PRELOADING_BULLET_FOUR` | Because the preloaded pages are encrypted, and the site or app linking to the pages is a Google site or app, Google servers don’t receive new information when privately preloading these pages. | disclosure, Google site |
| `IDS_PRELOAD_PAGES_STANDARD_PRELOADING_BULLET_THREE` | When a Google site or app asks to privately preload links on their page, Jatter encrypts and preloads pages through Google servers without cookies. This hides your identity from the preloaded site. | disclosure, Google site |
| `IDS_PRELOAD_PAGES_STANDARD_PRELOADING_SUMMARY` | Some of the pages you visit are preloaded. Pages may be preloaded through Google servers when linked from a Google site or app. | disclosure, Google site |
| `IDS_PRIVACY_CHROME_DATA_AND_GOOGLE_SERVICES_FOOTER` | You can {BEGIN_LINK1}manage what Jatter data is saved{END_LINK1} in your Google Account. For more settings that use data to improve your Jatter experience, go to {BEGIN_LINK2}Google Services{END_LINK2}. | Google Account, Google Services |
| `IDS_PRIVACY_CHROME_DATA_AND_GOOGLE_SERVICES_SIGNED_OUT_FOOTER` | For more settings that use data to improve your Jatter experience, go to {BEGIN_LINK}Google Services{END_LINK}. | Google Services |
| `IDS_PRIVACY_GUIDE_HISTORY_SYNC_ITEM_THREE` | The URLs you visit are saved to your Google Account | Google Account |
| `IDS_PRIVACY_GUIDE_HISTORY_SYNC_ITEM_TWO` | If Google is also your default search engine, you’ll see better, contextually relevant suggestions | claim |
| `IDS_PRIVACY_GUIDE_MSBB_ITEM_THREE` | URLs you visit are sent to Google to predict what sites you might visit next | disclosure |
| `IDS_PRIVACY_GUIDE_WEB_APP_ACTIVITY_DESCRIPTION` | Choose whether to include Jatter history for more personalized experiences in Google Services | Google services |
| `IDS_PRIVACY_SYNC_AND_SERVICES_LINK_LEGACY` | For more settings that relate to privacy, security, and data collection, see {BEGIN_LINK}Sync and Google Services{END_LINK} | Google services |
| `IDS_PWM_DISABLED_UPDATE_DIALOG_DESCRIPTION` | To start saving and using passwords with Password Manager, update Google Play services | Google Play |
| `IDS_QUICK_DELETE_DIALOG_SEARCH_HISTORY_DISAMBIGUATION_TEXT` | {BEGIN_LINK1}Search history{END_LINK1} and {BEGIN_LINK2}other forms of activity{END_LINK2} may be saved in your Google Account | Google Account |
| `IDS_SAFETY_CHECK_PASSWORDS_ERROR_SIGNED_OUT` | Sign in to your Google account to check your passwords | Google account |
| `IDS_SAFETY_HUB_ACCOUNT_PASSWORDS_COMPROMISED_EXIST` | {NUM_PASSWORDS, plural, =1 {1 compromised password in your Google Account} other {# compromised passwords in your Google Account}} | Google Account |
| `IDS_SAFETY_HUB_ACCOUNT_PASSWORD_CHECK_UNAVAILABLE_TITLE` | Can’t check passwords in your Google Account | Google Account |
| `IDS_SAFETY_HUB_GO_TO_GOOGLE_PLAY_BUTTON` | Go to Google Play | Google Play |
| `IDS_SAFETY_HUB_NO_ACCOUNT_PASSWORDS_TITLE` | No saved passwords in your Google Account | Google Account |
| `IDS_SAFETY_HUB_NO_COMPROMISED_ACCOUNT_PASSWORDS_TITLE` | No compromised passwords in your Google Account | Google Account |
| `IDS_SAFETY_HUB_PASSWORD_CHECK_SIGNED_OUT_SUMMARY` | To check for compromised passwords, sign in to your Google Account | Google Account |
| `IDS_SAFETY_HUB_REUSED_WEAK_ACCOUNT_PASSWORDS_TITLE` | Strengthen your passwords in your Google Account | Google Account |
| `IDS_SAFE_BROWSING_ENHANCED_PROTECTION_BULLET_ONE` | Warns you about dangerous sites, even ones Google didn’t know about before, by analyzing more data from sites than standard protection. You can choose to skip Jatter warnings. | claim |
| `IDS_SAFE_BROWSING_ENHANCED_PROTECTION_BULLET_SEVEN` | When you’re signed in, this data is linked to your Google Account to protect you across Google Services, for example increasing protection in Gmail after a security incident. | Google Account, Google services |
| `IDS_SAFE_BROWSING_ENHANCED_PROTECTION_BULLET_SIX` | Sends the URLs of sites you visit and a small sample of page content, downloads, extension activity, and system information to Google Safe Browsing to check if they’re harmful. | Google Safe Browsing |
| `IDS_SAFE_BROWSING_ENHANCED_PROTECTION_BULLET_THREE` | When you're signed in, protects you across Google Services. | Google services |
| `IDS_SAFE_BROWSING_ENHANCED_PROTECTION_SUMMARY_UPDATED` | Real-time, AI-powered protection against dangerous sites, downloads, and extensions that's based on your browsing data getting sent to Google | disclosure |
| `IDS_SAFE_BROWSING_NO_PROTECTION_SUMMARY` | Does not protect you against dangerous websites, downloads, and extensions. Your Safe Browsing settings in other Google products won't be affected. | Google products |
| `IDS_SAFE_BROWSING_STANDARD_PROTECTION_EXTENDED_REPORTING_SUMMARY` | Sends URLs of some pages you visit, limited system information, and some page content to Google, to help discover new threats and protect everyone on the web. | disclosure |
| `IDS_SAFE_BROWSING_STANDARD_PROTECTION_SUMMARY` | Protects against sites, downloads, and extensions that are known to be dangerous. If a page does something suspicious, URLs and bits of page content are sent to Google Safe Browsing. | Google Safe Browsing |
| `IDS_SAFE_BROWSING_STANDARD_PROTECTION_SUMMARY_PROXY` | Protects against sites, downloads, and extensions that are known to be dangerous. When you visit a site, Jatter sends an obfuscated portion of the URL to Google through a privacy server that hides your IP address. If a site does something suspicious, full URL… | disclosure |
| `IDS_SIGNIN_ACCOUNT_PICKER_BOTTOM_SHEET_SUBTITLE_FOR_EXTENSIONS` | To use this extension, sign in to Jatter. You'll also be able to use and save your passwords and more from your Google Account. | Google Account |
| `IDS_SIGNIN_FRE_FOOTER_METRICS_REPORTING` | To help improve the app, Jatter sends usage and crash data to Google. {BEGIN_UMA_LINK}Manage{END_UMA_LINK} | disclosure |
| `IDS_SIGNIN_FRE_UMA_DIALOG_SECOND_SECTION_BODY_WITH_HISTORY_SYNC` | Info is sent to Google about your Jatter usage, but it isn\u2019t tied to you\n\nIf Jatter crashes, details about the crash may include some personal info\n\nIf you sync your history to your Google Account, metrics may also include info about URLs you visit | disclosure, Google Account |
| `IDS_SIGN_IN_PERSONALIZE_GOOGLE_SERVICES_SUMMARY` | Control how browsing history is used with your other data across Google Services | Google services |
| `IDS_SIGN_OUT_MESSAGE` | Your passwords and other Jatter data that you saved in your Google Account will be removed from this device. To use them again in Jatter, sign back in. | Google Account |
| `IDS_SIGN_OUT_OF_CHROME_LINK_ADVANCED` | Deleting your browsing data doesn't sign you out of your Google Account. To do so, {BEGIN_LINK1}sign out of Jatter{END_LINK1}. | Google Account |
| `IDS_SIGN_OUT_REMOVE_EXTENSIONS_CHECKBOX_SUBTITLE` | Your extensions are saved in your Google Account, but any data they\u2019ve saved only on this device may be deleted | Google Account |
| `IDS_SIGN_OUT_UNSAVED_DATA_MESSAGE` | Some of your Jatter data hasn\u2019t been saved in your Google Account yet. Try waiting a few minutes before signing out. If you sign out now, the unsaved data will be deleted. | Google Account |
| `IDS_SYNC_ADDRESSES_BODY` | Addresses aren't encrypted with your passphrase. This lets you use them in other Google Services. | Google services |
| `IDS_SYNC_ENCRYPTION_CREATE_PASSPHRASE` | Payment methods and addresses won’t be encrypted. Browsing history from Jatter won’t sync. Only someone with your passphrase can read your encrypted data. The passphrase is not sent to or stored by Google. If you forget your passphrase or want to change this … | disclosure |
| `IDS_SYNC_ENTER_PASSPHRASE_BODY_WITH_EMAIL` | Your data is encrypted with your passphrase. Enter it to use and save Jatter data in your Google Account. | Google Account |
| `IDS_SYNC_ERROR_CARD_OUTDATED_GMS` | To save and use new passwords in your Google Account, update Google Play services | Google Account, Google Play |
| `IDS_SYNC_PASSPHRASE_ENCRYPTION_RESET_INSTRUCTIONS` | Passphrase encryption doesn’t include payment methods and addresses from Google Pay. To change this setting, {BEGIN_LINK}delete the Jatter data in your account{END_LINK}. | Google Pay |
| `IDS_SYNC_PASSPHRASE_TYPE_CUSTOM` | Use your own passphrase to encrypt all the Jatter data in your Google Account | Google Account |
| `IDS_SYNC_PASSPHRASE_TYPE_KEYSTORE` | Use Google’s default encryption for the passwords in your Google Account | claim, Google Account |
| `IDS_TIPS_PROMO_BOTTOM_SHEET_POSITIVE_BUTTON_TEXT_LENS` | Open Google Lens | Google Lens |
| `IDS_TIPS_PROMO_BOTTOM_SHEET_SECOND_STEP_LENS` | Tap the Google Lens icon | Google Lens |
| `IDS_TIPS_PROMO_BOTTOM_SHEET_TITLE_LENS` | Search with Google Lens | Google Lens |
| `IDS_URL_KEYED_ANONYMIZED_DATA_SUMMARY` | Sends URLs of pages you visit to Google | disclosure |
| `IDS_USAGE_AND_CRASH_REPORTS_SUMMARY` | Automatically sends usage statistics and crash reports to Google | disclosure |
| `IDS_USING_GOOGLE` | Using Google for search | disclosure |

### `components/autofill_strings.grdp` (105)

| Message | Now reads | Why |
|---|---|---|
| `IDS_AUTOFILL_ADDRESS_ALREADY_SAVED_IN_ACCOUNT_RECORD_TYPE_NOTICE` | You can use saved addresses across Google products. This address is saved in your Google Account, {ACCOUNT}. | Google Account, Google products |
| `IDS_AUTOFILL_ADDRESS_HOME_AND_WORK_RECORD_TYPE_NOTICE` | Info from your Google Account {ACCOUNT} can help you fill forms faster in Chrome | Google Account |
| `IDS_AUTOFILL_ADDRESS_HOME_RECORD_TYPE_NOTICE` | You can use saved addresses across Google products. This won’t change your existing home address. It’ll be saved in your Google Account, {ACCOUNT}. | Google Account, Google products |
| `IDS_AUTOFILL_ADDRESS_WILL_BE_SAVED_IN_ACCOUNT_RECORD_TYPE_NOTICE` | You can use saved addresses across Google products. This address will be saved in your Google Account, {ACCOUNT}. | Google Account, Google products |
| `IDS_AUTOFILL_ADDRESS_WORK_RECORD_TYPE_NOTICE` | You can use saved addresses across Google products. This won’t change your existing work address. It’ll be saved in your Google Account, {ACCOUNT}. | Google Account, Google products |
| `IDS_AUTOFILL_AI_ADD_DRIVERS_LICENSE_ENTITY_BRANDED` | Add driver's license to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_ADD_DRIVERS_LICENSE_ENTITY_VARIANT_1_BRANDED` | Add driver's license securely to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_ADD_ID_CARD_ENTITY_BRANDED` | Add ID card to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_ADD_ID_CARD_ENTITY_VARIANT_1_BRANDED` | Add ID card securely to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_ADD_KNOWN_TRAVELER_NUMBER_ENTITY_BRANDED` | Add Known Traveler Number to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_ADD_KNOWN_TRAVELER_NUMBER_ENTITY_VARIANT_1_BRANDED` | Add Known Traveler Number securely to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_ADD_PASSPORT_ENTITY_BRANDED` | Add passport to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_ADD_PASSPORT_ENTITY_VARIANT_1_BRANDED` | Add passport securely to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_ADD_REDRESS_NUMBER_ENTITY_BRANDED` | Add redress number to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_ADD_REDRESS_NUMBER_ENTITY_VARIANT_1_BRANDED` | Add redress number securely to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_ADD_VEHICLE_ENTITY_BRANDED` | Add vehicle to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_ADD_VEHICLE_ENTITY_VARIANT_1_BRANDED` | Add vehicle securely to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_ENTITY_STORED_IN_GOOGLE_WALLET_ACCESSIBILITY_LABEL` | Stored in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_LOCAL_SAVE_NOTIFICATION_DESCRIPTION` | Couldn't save this info to your Google Wallet. It's saved to Chrome on this device instead. Chrome will offer to save it to Wallet next time you use it. | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_DRIVERS_LICENSE_ENTITY_DIALOG_TITLE_ANDROID_BRANDED` | Save driver's license in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_DRIVERS_LICENSE_ENTITY_DIALOG_TITLE_ANDROID_VARIANT_1_BRANDED` | Save driver's license securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_DRIVERS_LICENSE_ENTITY_DIALOG_TITLE_BRANDED` | Save driver's license in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_DRIVERS_LICENSE_ENTITY_DIALOG_TITLE_VARIANT_1_BRANDED` | Save driver's license securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_ENTITY_IN_WALLET_SOURCE_NOTICE` | Save your info in {IDS_AUTOFILL_GOOGLE_WALLET_TITLE_1} and get things done faster, like filling forms across Google products. You can {BEGIN_LINK}manage your info{END_LINK} in {IDS_AUTOFILL_GOOGLE_WALLET_TITLE_2} for {ACCOUNT} | Google Wallet, Google products |
| `IDS_AUTOFILL_AI_SAVE_ENTITY_TO_WALLET_DIALOG_SUBTITLE` | Save your info to get things done faster, across Google products. Your info is saved to {IDS_AUTOFILL_GOOGLE_WALLET_TITLE} for {ACCOUNT}. | Google Wallet, Google products |
| `IDS_AUTOFILL_AI_SAVE_ENTITY_TO_WALLET_DIALOG_SUBTITLE_NEW` | Save your info in {GOOGLE_WALLET_TITLE_1} and get things done faster, like filling forms across Google products. You can {MANAGE_INFO_LINK} in {GOOGLE_WALLET_TITLE_2} for {ACCOUNT}. | Google Wallet, Google products |
| `IDS_AUTOFILL_AI_SAVE_ENTITY_TO_WALLET_DIALOG_SUBTITLE_PRIVATE_PASS` | Save your info in {GOOGLE_WALLET_TITLE} and get things done faster, like filling forms across Google products. You can control {HOW_INFO_IS_USED_LINK} in your private pass settings for {ACCOUNT}. {PRIVACY_POLICY_LINK} | Google Wallet, Google products |
| `IDS_AUTOFILL_AI_SAVE_ID_CARD_ENTITY_DIALOG_TITLE_BRANDED` | Save ID card in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_ID_CARD_ENTITY_DIALOG_TITLE_VARIANT_1_BRANDED` | Save ID card securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_KNOWN_TRAVELER_NUMBER_ENTITY_DIALOG_TITLE_ANDROID_BRANDED` | Save Known Traveler Number in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_KNOWN_TRAVELER_NUMBER_ENTITY_DIALOG_TITLE_ANDROID_VARIANT_1_BRANDED` | Save Known Traveler Number securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_KNOWN_TRAVELER_NUMBER_ENTITY_DIALOG_TITLE_BRANDED` | Save KTN in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_KNOWN_TRAVELER_NUMBER_ENTITY_DIALOG_TITLE_VARIANT_1_BRANDED` | Save KTN securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_NATIONAL_ID_CARD_ENTITY_DIALOG_TITLE_ANDROID_BRANDED` | Save identity card in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_NATIONAL_ID_CARD_ENTITY_DIALOG_TITLE_ANDROID_VARIANT_1_BRANDED` | Save identity card securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_OR_UPDATE_ENTITY_FAILED_WALLET_SAVE_DIALOG_DESCRIPTION` | Chrome will offer to save it to {IDS_AUTOFILL_GOOGLE_WALLET_TITLE} next time you use it | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_PASSPORT_ENTITY_DIALOG_TITLE_ANDROID_BRANDED` | Save passport in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_PASSPORT_ENTITY_DIALOG_TITLE_ANDROID_VARIANT_1_BRANDED` | Save passport securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_PASSPORT_ENTITY_DIALOG_TITLE_BRANDED` | Save passport in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_PASSPORT_ENTITY_DIALOG_TITLE_VARIANT_1_BRANDED` | Save passport securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_REDRESS_NUMBER_ENTITY_DIALOG_TITLE_ANDROID_BRANDED` | Save redress number in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_REDRESS_NUMBER_ENTITY_DIALOG_TITLE_ANDROID_VARIANT_1_BRANDED` | Save redress number securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_REDRESS_NUMBER_ENTITY_DIALOG_TITLE_BRANDED` | Save redress number in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_REDRESS_NUMBER_ENTITY_DIALOG_TITLE_VARIANT_1_BRANDED` | Save redress number securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_VEHICLE_ENTITY_DIALOG_TITLE_ANDROID_BRANDED` | Save vehicle in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_VEHICLE_ENTITY_DIALOG_TITLE_ANDROID_VARIANT_1_BRANDED` | Save vehicle securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_VEHICLE_ENTITY_DIALOG_TITLE_BRANDED` | Save vehicle in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_SAVE_VEHICLE_ENTITY_DIALOG_TITLE_VARIANT_1_BRANDED` | Save vehicle securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_DRIVERS_LICENSE_ENTITY_DIALOG_TITLE_ANDROID_BRANDED` | Update driver's license in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_DRIVERS_LICENSE_ENTITY_DIALOG_TITLE_ANDROID_VARIANT_1_BRANDED` | Update driver's license securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_DRIVERS_LICENSE_ENTITY_DIALOG_TITLE_BRANDED` | Update driver's license in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_DRIVERS_LICENSE_ENTITY_DIALOG_TITLE_VARIANT_1_BRANDED` | Update driver's license securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_ID_CARD_ENTITY_DIALOG_TITLE_BRANDED` | Update ID card in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_ID_CARD_ENTITY_DIALOG_TITLE_VARIANT_1_BRANDED` | Update ID card securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_KNOWN_TRAVELER_NUMBER_ENTITY_DIALOG_TITLE_ANDROID_BRANDED` | Update KTN in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_KNOWN_TRAVELER_NUMBER_ENTITY_DIALOG_TITLE_ANDROID_VARIANT_1_BRANDED` | Update KTN securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_KNOWN_TRAVELER_NUMBER_ENTITY_DIALOG_TITLE_BRANDED` | Update KTN in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_KNOWN_TRAVELER_NUMBER_ENTITY_DIALOG_TITLE_VARIANT_1_BRANDED` | Update KTN securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_NATIONAL_ID_CARD_ENTITY_DIALOG_TITLE_ANDROID_BRANDED` | Update identity card in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_NATIONAL_ID_CARD_ENTITY_DIALOG_TITLE_ANDROID_VARIANT_1_BRANDED` | Update identity card securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_PASSPORT_ENTITY_DIALOG_TITLE_ANDROID_BRANDED` | Update passport in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_PASSPORT_ENTITY_DIALOG_TITLE_ANDROID_VARIANT_1_BRANDED` | Update passport securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_PASSPORT_ENTITY_DIALOG_TITLE_BRANDED` | Update passport in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_PASSPORT_ENTITY_DIALOG_TITLE_VARIANT_1_BRANDED` | Update passport securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_REDRESS_NUMBER_ENTITY_DIALOG_TITLE_ANDROID_BRANDED` | Update redress number in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_REDRESS_NUMBER_ENTITY_DIALOG_TITLE_ANDROID_VARIANT_1_BRANDED` | Update redress number securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_REDRESS_NUMBER_ENTITY_DIALOG_TITLE_BRANDED` | Update redress number in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_REDRESS_NUMBER_ENTITY_DIALOG_TITLE_VARIANT_1_BRANDED` | Update redress number securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_VEHICLE_ENTITY_DIALOG_TITLE_ANDROID_BRANDED` | Update vehicle in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_VEHICLE_ENTITY_DIALOG_TITLE_ANDROID_VARIANT_1_BRANDED` | Update vehicle securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_VEHICLE_ENTITY_DIALOG_TITLE_BRANDED` | Update vehicle in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_UPDATE_VEHICLE_ENTITY_DIALOG_TITLE_VARIANT_1_BRANDED` | Update vehicle securely in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_VALUABLES_IPH_TITLE` | Now you can autofill more info from Google Wallet | Google Wallet |
| `IDS_AUTOFILL_AI_WALLET_UPDATE_OR_MIGRATE_FAILURE_NOTIFICATION` | Couldn't save to Google Wallet | Google Wallet |
| `IDS_AUTOFILL_DELETE_ACCOUNT_ADDRESS_RECORD_TYPE_NOTICE` | This address will be deleted from your Google Account, {ACCOUNT} | Google Account |
| `IDS_AUTOFILL_DISABLE_SETTINGS_EXPLANATION` | To enable these settings and use payment info from your Google Account, visit autofill services settings. | Google Account |
| `IDS_AUTOFILL_DISABLE_SETTINGS_EXPLANATION_V2` | To enable these settings and use info from your Google Account, visit autofill services settings | Google Account |
| `IDS_AUTOFILL_IPH_ACCOUNT_NAME_EMAIL_SUGGESTION` | Autofill your name and email address from your Google Account | Google Account |
| `IDS_AUTOFILL_IPH_ACCOUNT_NAME_EMAIL_SUGGESTION_SCREENREADER` | Autofill your name and email address from your Google Account | Google Account |
| `IDS_AUTOFILL_IPH_EXTERNAL_ACCOUNT_PROFILE_SUGGESTION` | You can now use addresses from your Google Account | Google Account |
| `IDS_AUTOFILL_IPH_HOME_AND_WORK_ACCOUNT_PROFILE_SUGGESTION` | Autofill your home and work addresses from your Google Account | Google Account |
| `IDS_AUTOFILL_IPH_HOME_AND_WORK_ACCOUNT_PROFILE_SUGGESTION_SCREENREADER` | Autofill your home and work addresses from your Google Account | Google Account |
| `IDS_AUTOFILL_IPH_LOYALTY_CARD_SUGGESTION_BODY` | Manage loyalty cards or turn these suggestions off in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_IPH_LOYALTY_CARD_SUGGESTION_SCREENREADER` | Now you can autofill loyalty cards from Google Wallet | Google Wallet |
| `IDS_AUTOFILL_IPH_LOYALTY_CARD_SUGGESTION_TITLE` | Now you can autofill loyalty cards from Google Wallet | Google Wallet |
| `IDS_AUTOFILL_LOCAL_PROFILE_MIGRATION_PROMPT_NOTICE` | This address is currently saved to this device. To use it across Google products, save it in your Google Account, {ACCOUNT}. | Google Account, Google products |
| `IDS_AUTOFILL_MANAGE_LOYALTY_CARDS_A11Y_HINT` | Manage loyalty cards in Google Wallet | Google Wallet |
| `IDS_AUTOFILL_REMOVE_ACCOUNT_NAME_AND_EMAIL_PROFILE_SUGGESTION_CONFIRMATION_BODY` | You can edit your name in your {BEGIN_LINK}Google Account{END_LINK} {ACCOUNT} | Google Account |
| `IDS_AUTOFILL_REMOVE_HOME_PROFILE_SUGGESTION_CONFIRMATION_BODY` | Your home address can help you get things done across Google services, like more relevant Search results and directions in Google Maps. You can edit or delete your address {BEGIN_LINK}in your Google Account {ACCOUNT}{END_LINK}. | Google Account, Google services |
| `IDS_AUTOFILL_REMOVE_WORK_PROFILE_SUGGESTION_CONFIRMATION_BODY` | Your work address can help you get things done across Google services, like more relevant Search results and directions in Google Maps. You can edit or delete your address {BEGIN_LINK}in your Google Account {ACCOUNT}{END_LINK}. | Google Account, Google services |
| `IDS_AUTOFILL_SAVE_IN_ACCOUNT_MESSAGE_ADDRESS_MIGRATION_RECORD_TYPE_NOTICE` | You will be able to use it across Google products | Google products |
| `IDS_AUTOFILL_SAVE_IN_ACCOUNT_MESSAGE_ADDRESS_RECORD_TYPE_NOTICE` | In your Google Account, {ACCOUNT} | Google Account |
| `IDS_AUTOFILL_SAVE_IN_ACCOUNT_PROMPT_ADDRESS_SOURCE_NOTICE` | You can use saved addresses across Google products. This address will be saved in your Google Account, {ACCOUNT}. | Google Account, Google products |
| `IDS_AUTOFILL_SYNCABLE_PROFILE_MIGRATION_PROMPT_NOTICE` | This address is currently saved to Chrome. To use it across Google products, save it in your Google Account, {ACCOUNT}. | Google Account, Google products |
| `IDS_AUTOFILL_THIRD_PARTY_FILLING_DEFAULT_DESCRIPTION` | Use info saved in your Google Account to autofill passwords, passkeys, addresses, payment methods, and other info | Google Account |
| `IDS_AUTOFILL_UPDATE_PROMPT_ACCOUNT_ADDRESS_SOURCE_NOTICE` | You can use saved addresses across Google products. This address is saved in your Google Account, {ACCOUNT}. | Google Account, Google products |
| `IDS_AUTOFILL_WALLET_DATA_SHARING_PROMO_BUTTON_LABEL` | Open Google Wallet | Google Wallet |
| `IDS_AUTOFILL_WALLET_REMINDER_NOTICE_TITLE` | Your Google Wallet settings apply to info saved from Chrome | Google Wallet |
| `IDS_IOS_AUTOFILL_HOME_WORK_PROFILE_FOOTER` | Info from your Google Account {USER_EMAIL} can help you fill forms faster in Chrome | Google Account |
| `IDS_IOS_AUTOFILL_MIGRATE_ADDRESS_IN_ACCOUNT_MESSAGE_SUBTITLE` | You can use it across Google products | Google products |
| `IDS_IOS_AUTOFILL_SAVE_ADDRESS_IN_ACCOUNT_FOOTER` | You can use saved addresses across Google products. This address will be saved in your Google Account, {USER_EMAIL}. | Google Account, Google products |
| `IDS_IOS_AUTOFILL_SAVE_ADDRESS_IN_ACCOUNT_MESSAGE_SUBTITLE` | In your Google Account, {USER_EMAIL} | Google Account |
| `IDS_PAYMENT_METHODS_SETTINGS_LOYALTY_CARDS_DESCRIPTION` | Manage your loyalty cards in Google Wallet | Google Wallet |
| `IDS_SETTINGS_AUTOFILL_AI_TO_CONSIDER_DATA_USAGE` | To offer suggestions and improve this feature, the page’s URL and content are shared with Google | disclosure |
| `IDS_SYNC_DATATYPE_PAYMENTS_AND_INFO` | Payment methods and other info from Google Wallet | Google Wallet |

### `components/password_manager_strings.grdp` (4)

| Message | Now reads | Why |
|---|---|---|
| `IDS_PASSWORD_MANAGER_LEAK_HELP_MESSAGE` | When you use a password, Chrome warns you if it has been published online. When doing this, your passwords and usernames are encrypted, so they can’t be read by anyone, including Google. | disclosure |
| `IDS_PASSWORD_MANAGER_LEAK_HELP_MESSAGE` | When you use a password, Jatter warns you if it has been published online. When doing this, your passwords and usernames are encrypted, so they can’t be read by anyone, including Google. | disclosure |
| `IDS_PASSWORD_MANAGER_MANAGEMENT_BUBBLE_LINK_TEXT_MOVE_PASSWORD` | save it in your Google Account | Google Account |
| `IDS_PASSWORD_MANAGER_PENDING_STATE` | To use the passwords and more saved in your Google Account, verify it's you | Google Account |
