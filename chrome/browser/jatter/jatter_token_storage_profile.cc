// JatterTokenStorage::GetOrCreate(), apart from jatter_token_storage.cc so that
// jatter_unittests can link the storage without Profile and BrowserProcess.

#include "base/memory/ptr_util.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/jatter/jatter_token_storage.h"
#include "chrome/browser/profiles/profile.h"

namespace {
const char kUserDataKey[] = "JatterTokenStorage";
}  // namespace

JatterTokenStorage* JatterTokenStorage::GetOrCreate(Profile* profile) {
  JatterTokenStorage* storage =
      static_cast<JatterTokenStorage*>(profile->GetUserData(kUserDataKey));
  if (!storage) {
    // The key pair is encrypted with the browser's OSCrypt Async: the
    // Keychain on Mac, DPAPI on Windows, a fixed key on Android. M147's
    // OSCrypt (sync) used the same keys, so its data still decrypts.
    storage = new JatterTokenStorage(
        profile->GetPrefs(),
        g_browser_process ? g_browser_process->os_crypt_async() : nullptr);
    profile->SetUserData(kUserDataKey, base::WrapUnique(storage));
  }
  return storage;
}
