#include "chrome/browser/jatter/jatter_token_storage.h"

#include <string_view>
#include <utility>

#include "base/base64.h"
#include "base/base64url.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/memory/ptr_util.h"
#include "base/strings/string_split.h"
#include "base/values.h"
#include "chrome/browser/jatter/encryption/jatter_encryptor.h"
#include "chrome/common/pref_names.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/prefs/pref_service.h"

namespace {

// Whether `signature` is known not to belong to `private_key` (base64).
bool SignatureMismatchesKey(const std::string& private_key,
                            const std::string& signature) {
  std::string decoded_key;
  return base::Base64Decode(private_key, &decoded_key) &&
         JatterEncryptor::DeriveSignature(decoded_key) != signature;
}

// Decrypts the base64 ciphertext in `field` of `dict`. Values that M147
// encrypted with OSCrypt (sync) decrypt too: on each platform, the browser's
// key providers read the same "v10" format with the same key. The exception is
// Mac with a non-default user data dir, where 159 withholds the "v10" key.
std::optional<std::string> DecryptField(
    const os_crypt_async::Encryptor& encryptor,
    const base::DictValue& dict,
    std::string_view field,
    bool& should_reencrypt,
    bool& temporarily_unavailable) {
  const std::string* encoded = dict.FindString(field);
  std::string ciphertext;
  if (!encoded || !base::Base64Decode(*encoded, &ciphertext)) {
    return std::nullopt;
  }
  os_crypt_async::Encryptor::DecryptFlags flags;
  std::string plaintext;
  if (!encryptor.DecryptString(ciphertext, &plaintext, &flags)) {
    temporarily_unavailable |= flags.temporarily_unavailable;
    return std::nullopt;
  }
  should_reencrypt |= flags.should_reencrypt;
  return plaintext;
}

// Stores `value` in `field` of `dict`, encrypted and base64 encoded. Without a
// value, or if encryption is unavailable, removes the field: prefs never keep
// a value that differs from the one in memory.
void SetEncryptedOrRemove(const os_crypt_async::Encryptor& encryptor,
                          base::DictValue& dict,
                          std::string_view field,
                          const std::optional<std::string>& value) {
  std::string ciphertext;
  if (value && encryptor.EncryptString(*value, &ciphertext)) {
    dict.Set(field, base::Base64Encode(ciphertext));
  } else {
    dict.Remove(field);
  }
}

}  // namespace

// static
std::unique_ptr<JatterTokenStorage> JatterTokenStorage::CreateForTesting(
    PrefService* prefs,
    os_crypt_async::OSCryptAsync* os_crypt_async) {
  return base::WrapUnique(new JatterTokenStorage(prefs, os_crypt_async));
}

JatterTokenStorage::JatterTokenStorage(
    PrefService* prefs,
    os_crypt_async::OSCryptAsync* os_crypt_async)
    : prefs_(prefs) {
  LoadFromPrefs();
  if (os_crypt_async) {
    // Runs OnEncryptorReady() right away if the Encryptor is already there.
    os_crypt_async->GetInstance(base::BindOnce(
        &JatterTokenStorage::OnEncryptorReady, weak_factory_.GetWeakPtr()));
  }
}

JatterTokenStorage::~JatterTokenStorage() = default;

std::string JatterTokenStorage::ExtractUidFromToken(const std::string& id_token) const {
  std::vector<std::string> parts =
      base::SplitString(id_token, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  if (parts.size() < 2) {
    return "";
  }

  std::string payload;
  if (base::Base64UrlDecode(parts[1], base::Base64UrlDecodePolicy::IGNORE_PADDING, &payload)) {
    std::optional<base::Value> json =
        base::JSONReader::Read(payload, base::JSON_PARSE_RFC);
    if (json && json->is_dict()) {
      if (const std::string* sub = json->GetDict().FindString("user_id")) {
        return *sub;
      }
    }
  }
  return "";
}

void JatterTokenStorage::SetTokens(const std::string& id_token,
                                   const std::string& refresh_token) {
  id_token_ = id_token;
  refresh_token_ = refresh_token;

  std::string new_uid = ExtractUidFromToken(id_token_);

  if (!new_uid.empty()) {
    // If we had keys tied to an actual prior user, and the new token is for someone else:
    if (!key_owner_uid_.empty() && key_owner_uid_ != new_uid) {
      ClearEncryptionPair();
    } else {
      // Bind the incoming/current keys to this newly authenticated UID
      key_owner_uid_ = new_uid;
      SaveEncryptionPairToPrefs();
    }
    current_uid_ = new_uid;
  }

  SaveToPrefs();
  tokens_changed_callbacks_.Notify();
}

base::CallbackListSubscription JatterTokenStorage::AddTokensChangedCallback(
    base::RepeatingClosure callback) {
  return tokens_changed_callbacks_.Add(std::move(callback));
}

void JatterTokenStorage::SetPrivateKey(const std::string& private_key) {
  private_key_ = private_key;
  signature_ = std::nullopt;  // Incomplete until signature arrives (R2.2)
  // Bind to current_uid_ if known; otherwise SetTokens will bind it upon token arrival
  key_owner_uid_ = current_uid_;
  // A new pair replaces the stored one, loaded or not.
  private_key_replaced_ = true;
  signature_replaced_ = true;
  stored_pair_unavailable_ = false;
  SaveEncryptionPairToPrefs();
}

void JatterTokenStorage::SetPrivateKeySignature(const std::string& signature) {
  signature_replaced_ = true;
  // Verify the incoming signature against the key, if there is one. A key that
  // is still loading is checked in OnEncryptorReady().
  if (private_key_ && SignatureMismatchesKey(*private_key_, signature)) {
    // Mismatch: The blobs would be encrypted under a different key than the
    // signature claims. Treat the pair as incomplete to force a plaintext
    // fallback.
    signature_ = std::nullopt;
  } else {
    signature_ = signature;
  }
  SaveEncryptionPairToPrefs();
}

std::string JatterTokenStorage::GetIdToken() const { return id_token_; }
std::string JatterTokenStorage::GetRefreshToken() const { return refresh_token_; }

std::optional<std::string> JatterTokenStorage::GetRawPrivateKey() const {
  return private_key_; // Returns the anonymous key without requiring a signature
}

std::optional<std::string> JatterTokenStorage::GetPrivateKey() const {
  if (private_key_ && signature_) return private_key_;
  return std::nullopt; // Incomplete
}

std::optional<std::string> JatterTokenStorage::GetPrivateKeySignature() const {
  if (private_key_ && signature_) return signature_;
  return std::nullopt; // Incomplete
}

void JatterTokenStorage::LoadFromPrefs() {
  const base::DictValue& dict =
      prefs_->GetDict(prefs::kJatterAuthenticationToken);

  if (const std::string* id_token = dict.FindString("id_token")) {
    id_token_ = *id_token;
    current_uid_ = ExtractUidFromToken(id_token_);
  }
  if (const std::string* refresh_token = dict.FindString("refresh_token")) {
    refresh_token_ = *refresh_token;
  }

  if (const std::string* owner = dict.FindString("key_owner_uid")) {
    key_owner_uid_ = *owner;
  }
}

void JatterTokenStorage::DetachFromPrefs() {
  prefs_ = nullptr;
}

void JatterTokenStorage::OnEncryptorReady(
    scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  encryptor_ = std::move(encryptor);
  if (!prefs_) {
    return;
  }

  // Load the stored key pair, except what the setters already replaced.
  const base::DictValue& dict =
      prefs_->GetDict(prefs::kJatterAuthenticationToken);
  bool should_reencrypt = false;
  if (!private_key_replaced_) {
    private_key_ = DecryptField(*encryptor_, dict, "enc_private_key",
                                should_reencrypt, stored_pair_unavailable_);
  }
  if (!signature_replaced_) {
    signature_ = DecryptField(*encryptor_, dict, "enc_signature",
                              should_reencrypt, stored_pair_unavailable_);
  } else if (!private_key_replaced_ && private_key_ && signature_ &&
             SignatureMismatchesKey(*private_key_, *signature_)) {
    // The signature arrived before the stored key it had to match.
    signature_ = std::nullopt;
  }

  // Write what the setters asked to save, and re-encrypt values that an older
  // key encrypted (for example, App-Bound encryption on Windows).
  if (save_pending_ || should_reencrypt) {
    save_pending_ = false;
    SaveEncryptionPairToPrefs();
  }
}

void JatterTokenStorage::SaveToPrefs() {
  if (!prefs_) {
    return;
  }
  base::DictValue dict =
      prefs_->GetDict(prefs::kJatterAuthenticationToken).Clone();
  dict.Set("id_token", id_token_);
  dict.Set("refresh_token", refresh_token_);
  prefs_->SetDict(prefs::kJatterAuthenticationToken, std::move(dict));
}

void JatterTokenStorage::SaveEncryptionPairToPrefs() {
  if (!encryptor_) {
    // OnEncryptorReady() saves, after loading what the setters didn't replace.
    save_pending_ = true;
    return;
  }
  if (stored_pair_unavailable_ || !prefs_) {
    // Keep the stored pair for a run that can decrypt it.
    return;
  }

  base::DictValue dict =
      prefs_->GetDict(prefs::kJatterAuthenticationToken).Clone();
  SetEncryptedOrRemove(*encryptor_, dict, "enc_private_key", private_key_);
  SetEncryptedOrRemove(*encryptor_, dict, "enc_signature", signature_);

  if (!key_owner_uid_.empty() && private_key_) {
    dict.Set("key_owner_uid", key_owner_uid_);
  } else {
    dict.Remove("key_owner_uid");
  }

  prefs_->SetDict(prefs::kJatterAuthenticationToken, std::move(dict));
}

void JatterTokenStorage::ClearEncryptionPair() {
  private_key_ = std::nullopt;
  signature_ = std::nullopt;
  key_owner_uid_.clear();
  private_key_replaced_ = true;
  signature_replaced_ = true;
  stored_pair_unavailable_ = false;

  // Removing needs no Encryptor, so it happens now, even if the stored pair
  // hasn't loaded: another user's pair must not survive a restart.
  if (!prefs_) {
    return;
  }
  base::DictValue dict =
      prefs_->GetDict(prefs::kJatterAuthenticationToken).Clone();
  dict.Remove("enc_private_key");
  dict.Remove("enc_signature");
  dict.Remove("key_owner_uid");
  prefs_->SetDict(prefs::kJatterAuthenticationToken, std::move(dict));
}
