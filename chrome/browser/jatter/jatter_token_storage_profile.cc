// JatterTokenStorage::GetOrCreate(), apart from jatter_token_storage.cc so that
// jatter_unittests can link the storage without Profile and BrowserProcess.

#include "base/memory/ptr_util.h"
#include "base/scoped_observation.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/jatter/jatter_token_storage.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_observer.h"

namespace {

const char kUserDataKey[] = "JatterTokenStorage";

// The storage as profile user data. The profile frees its prefs before its
// user data, so the storage lets go of them when the profile is about to be
// destroyed.
class ProfileTokenStorage : public JatterTokenStorage, public ProfileObserver {
 public:
  ProfileTokenStorage(Profile* profile,
                      os_crypt_async::OSCryptAsync* os_crypt_async)
      : JatterTokenStorage(profile->GetPrefs(), os_crypt_async) {
    observation_.Observe(profile);
  }

  // ProfileObserver:
  void OnProfileWillBeDestroyed(Profile* profile) override {
    observation_.Reset();
    DetachFromPrefs();
  }

 private:
  base::ScopedObservation<Profile, ProfileObserver> observation_{this};
};

}  // namespace

JatterTokenStorage* JatterTokenStorage::GetOrCreate(Profile* profile) {
  JatterTokenStorage* storage =
      static_cast<JatterTokenStorage*>(profile->GetUserData(kUserDataKey));
  if (!storage) {
    // The key pair is encrypted with the browser's OSCrypt Async: the
    // Keychain on Mac, DPAPI on Windows, a fixed key on Android. M147's
    // OSCrypt (sync) used the same keys, so its data still decrypts.
    storage = new ProfileTokenStorage(
        profile,
        g_browser_process ? g_browser_process->os_crypt_async() : nullptr);
    profile->SetUserData(kUserDataKey, base::WrapUnique(storage));
  }
  return storage;
}
