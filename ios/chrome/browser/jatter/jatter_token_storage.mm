#import "ios/chrome/browser/jatter/jatter_token_storage.h"

#import <string_view>
#import <utility>

#import "base/base64.h"
#import "base/base64url.h"
#import "base/functional/bind.h"
#import "base/json/json_reader.h"
#import "base/memory/ptr_util.h"
#import "base/strings/string_split.h"
#import "base/values.h"
#import "components/os_crypt/async/browser/os_crypt_async.h"
#import "components/prefs/pref_service.h"
#import "ios/chrome/browser/jatter/jatter_encryptor.h"
#import "ios/chrome/browser/shared/model/application_context/application_context.h"
#import "ios/chrome/browser/shared/model/profile/profile_ios.h"

namespace prefs {
const char kJatterAuthenticationToken[] = "jatter.authentication_token";
}

namespace {
const char kUserDataKey[] = "JatterTokenStorage";

// Whether `signature` is known not to belong to `private_key` (base64).
bool SignatureMismatchesKey(const std::string& private_key,
                            const std::string& signature) {
  std::string decoded_key;
  return base::Base64Decode(private_key, &decoded_key) &&
         JatterEncryptor::DeriveSignature(decoded_key) != signature;
}

// Decrypts the base64 ciphertext in `field` of `dict`. Values that M147
// encrypted with OSCrypt (sync) decrypt too: both use the "Chromium Safe
// Storage" Keychain item, the same key derivation and the "v10" format.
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

JatterTokenStorage* JatterTokenStorage::GetOrCreate(ProfileIOS* profile) {
  JatterTokenStorage* storage =
      static_cast<JatterTokenStorage*>(profile->GetUserData(kUserDataKey));
  if (!storage) {
    storage = new JatterTokenStorage(profile);
    profile->SetUserData(kUserDataKey, base::WrapUnique(storage));
  }
  return storage;
}

JatterTokenStorage::JatterTokenStorage(ProfileIOS* profile) : profile_(profile) {
  LoadFromPrefs();
  // The application context's OSCryptAsync uses the Keychain key provider.
  // GetInstance() runs OnEncryptorReady() right away if the Encryptor is
  // already there.
  ApplicationContext* application_context = GetApplicationContext();
  if (application_context && application_context->GetOSCryptAsync()) {
    application_context->GetOSCryptAsync()->GetInstance(base::BindOnce(
        &JatterTokenStorage::OnEncryptorReady, weak_factory_.GetWeakPtr()));
  }
}

JatterTokenStorage::~JatterTokenStorage() = default;

std::string JatterTokenStorage::ExtractUidFromToken(const std::string& id_token) const {
  std::vector<std::string> parts =
      base::SplitString(id_token, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  if (parts.size() < 2) return "";

  std::string payload;
  if (base::Base64UrlDecode(parts[1], base::Base64UrlDecodePolicy::IGNORE_PADDING, &payload)) {
    std::optional<base::Value> json = base::JSONReader::Read(payload, base::JSON_PARSE_RFC);
    if (json && json->is_dict()) {
      if (const std::string* sub = json->GetDict().FindString("user_id")) return *sub;
    }
  }
  return "";
}

void JatterTokenStorage::SetTokens(const std::string& id_token, const std::string& refresh_token) {
  id_token_ = id_token;
  refresh_token_ = refresh_token;

  std::string new_uid = ExtractUidFromToken(id_token_);
  if (!new_uid.empty()) {
    if (!key_owner_uid_.empty() && key_owner_uid_ != new_uid) {
      ClearEncryptionPair();
    } else {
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
  signature_ = std::nullopt;
  key_owner_uid_ = current_uid_;
  // A new pair replaces the stored one, loaded or not.
  private_key_replaced_ = true;
  signature_replaced_ = true;
  stored_pair_unavailable_ = false;
  SaveEncryptionPairToPrefs();
}

void JatterTokenStorage::SetPrivateKeySignature(const std::string& signature) {
  signature_replaced_ = true;
  // A key that is still loading is checked in OnEncryptorReady().
  if (private_key_ && SignatureMismatchesKey(*private_key_, signature)) {
    signature_ = std::nullopt;
  } else {
    signature_ = signature;
  }
  SaveEncryptionPairToPrefs();
}

std::string JatterTokenStorage::GetIdToken() const { return id_token_; }
std::string JatterTokenStorage::GetRefreshToken() const { return refresh_token_; }
std::optional<std::string> JatterTokenStorage::GetRawPrivateKey() const { return private_key_; }
std::optional<std::string> JatterTokenStorage::GetPrivateKey() const {
  if (private_key_ && signature_) return private_key_;
  return std::nullopt;
}
std::optional<std::string> JatterTokenStorage::GetPrivateKeySignature() const {
  if (private_key_ && signature_) return signature_;
  return std::nullopt;
}

void JatterTokenStorage::LoadFromPrefs() {
  const base::DictValue& dict = profile_->GetPrefs()->GetDict(prefs::kJatterAuthenticationToken);

  if (const std::string* id_token = dict.FindString("id_token")) {
    id_token_ = *id_token;
    current_uid_ = ExtractUidFromToken(id_token_);
  }
  if (const std::string* refresh_token = dict.FindString("refresh_token")) refresh_token_ = *refresh_token;
  if (const std::string* owner = dict.FindString("key_owner_uid")) {
    key_owner_uid_ = *owner;
  }
}

void JatterTokenStorage::OnEncryptorReady(
    scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  encryptor_ = std::move(encryptor);

  // Load the stored key pair, except what the setters already replaced.
  const base::DictValue& dict =
      profile_->GetPrefs()->GetDict(prefs::kJatterAuthenticationToken);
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

  if (save_pending_ || should_reencrypt) {
    save_pending_ = false;
    SaveEncryptionPairToPrefs();
  }
}

void JatterTokenStorage::SaveToPrefs() {
  base::DictValue dict = profile_->GetPrefs()->GetDict(prefs::kJatterAuthenticationToken).Clone();
  dict.Set("id_token", id_token_);
  dict.Set("refresh_token", refresh_token_);
  profile_->GetPrefs()->SetDict(prefs::kJatterAuthenticationToken, std::move(dict));
}

void JatterTokenStorage::SaveEncryptionPairToPrefs() {
  if (!encryptor_) {
    // OnEncryptorReady() saves, after loading what the setters didn't replace.
    save_pending_ = true;
    return;
  }
  if (stored_pair_unavailable_) {
    // Keep the stored pair for a run that can decrypt it.
    return;
  }

  base::DictValue dict =
      profile_->GetPrefs()->GetDict(prefs::kJatterAuthenticationToken).Clone();
  SetEncryptedOrRemove(*encryptor_, dict, "enc_private_key", private_key_);
  SetEncryptedOrRemove(*encryptor_, dict, "enc_signature", signature_);

  if (!key_owner_uid_.empty() && private_key_) dict.Set("key_owner_uid", key_owner_uid_);
  else dict.Remove("key_owner_uid");

  profile_->GetPrefs()->SetDict(prefs::kJatterAuthenticationToken, std::move(dict));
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
  base::DictValue dict =
      profile_->GetPrefs()->GetDict(prefs::kJatterAuthenticationToken).Clone();
  dict.Remove("enc_private_key");
  dict.Remove("enc_signature");
  dict.Remove("key_owner_uid");
  profile_->GetPrefs()->SetDict(prefs::kJatterAuthenticationToken,
                                std::move(dict));
}
