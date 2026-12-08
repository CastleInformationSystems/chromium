#ifndef JATTER_TOKEN_STORAGE_H_
#define JATTER_TOKEN_STORAGE_H_

#include <memory>
#include <optional>
#include <string>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/supports_user_data.h"

class PrefService;
class Profile;

namespace os_crypt_async {
class Encryptor;
class OSCryptAsync;
}  // namespace os_crypt_async

// The browser's copy of the user's Jatter tokens and encryption key pair.
//
// The tokens are stored in prefs as they are, and load synchronously. The key
// pair is stored encrypted with OSCrypt Async, so it loads when the Encryptor
// is ready, shortly after startup. Until then the key pair getters return only
// what was set since, and the setters keep their values in memory and write
// them once the Encryptor is ready.
class JatterTokenStorage : public base::SupportsUserData::Data {
 public:
  // Defined in jatter_token_storage_profile.cc.
  static JatterTokenStorage* GetOrCreate(Profile* profile);

  // A storage over `prefs` that no Profile owns. The key pair loads when
  // `os_crypt_async` vends its Encryptor.
  static std::unique_ptr<JatterTokenStorage> CreateForTesting(
      PrefService* prefs,
      os_crypt_async::OSCryptAsync* os_crypt_async);

  JatterTokenStorage(const JatterTokenStorage&) = delete;
  JatterTokenStorage& operator=(const JatterTokenStorage&) = delete;

  ~JatterTokenStorage() override;

  void SetTokens(const std::string& id_token, const std::string& refresh_token);
  // NEW MODE: Strict check requiring both key AND signature.
  // Used for R2.2 telemetry metadata (logWebPageVisits, setIngestionPermission)
  void SetPrivateKey(const std::string& private_key);
  void SetPrivateKeySignature(const std::string& signature);

  // LEGACY MODE: Returns the key even if the user is anonymous (no signature).
  // Used exclusively for RAG document chunk encryption.
  std::optional<std::string> GetRawPrivateKey() const;

  // The Jatter user the tokens are for; empty until the web app signs in.
  const std::string& GetUid() const { return current_uid_; }

  // Runs `callback` after SetTokens(): a sign-in, another user, or a refresh.
  base::CallbackListSubscription AddTokensChangedCallback(
      base::RepeatingClosure callback);

  std::string GetIdToken() const;
  std::string GetRefreshToken() const;

  // Returns the key/signature ONLY if both are present and valid for the current user.
  std::optional<std::string> GetPrivateKey() const;
  std::optional<std::string> GetPrivateKeySignature() const;

 protected:
  // Without `os_crypt_async`, the stored key pair never loads, and the setters
  // keep the key pair in memory only.
  JatterTokenStorage(PrefService* prefs,
                     os_crypt_async::OSCryptAsync* os_crypt_async);

  // Stops using the prefs, before their owner frees them. Afterwards the
  // storage keeps working in memory only.
  void DetachFromPrefs();

 private:
  // Loads the tokens and the key owner. The key pair waits for the Encryptor.
  void LoadFromPrefs();
  // Loads the key pair, keeping what the setters put in memory before then.
  void OnEncryptorReady(scoped_refptr<os_crypt_async::Encryptor> encryptor);
  void SaveToPrefs();
  void SaveEncryptionPairToPrefs();
  // Forgets the key pair, in memory and in prefs.
  void ClearEncryptionPair();
  std::string ExtractUidFromToken(const std::string& id_token) const;

  raw_ptr<PrefService> prefs_;
  std::string id_token_;
  std::string refresh_token_;
  std::string current_uid_;
  std::string key_owner_uid_;

  std::optional<std::string> private_key_;
  std::optional<std::string> signature_;

  // Null until OSCryptAsync vends it.
  scoped_refptr<os_crypt_async::Encryptor> encryptor_;
  // A setter replaced the key or the signature in this run. When the Encryptor
  // arrives, the value in memory wins over the stored one.
  bool private_key_replaced_ = false;
  bool signature_replaced_ = false;
  // A save was asked for before the Encryptor was ready.
  bool save_pending_ = false;
  // The stored pair can't be decrypted in this run, but might be in a later
  // one (for example, the user denied Keychain access). It stays in prefs
  // until a new key or another user replaces it.
  bool stored_pair_unavailable_ = false;

  base::RepeatingClosureList tokens_changed_callbacks_;

  base::WeakPtrFactory<JatterTokenStorage> weak_factory_{this};
};

#endif  // JATTER_TOKEN_STORAGE_H_
