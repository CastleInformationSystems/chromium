#ifndef IOS_CHROME_BROWSER_JATTER_JATTER_TOKEN_STORAGE_H_
#define IOS_CHROME_BROWSER_JATTER_JATTER_TOKEN_STORAGE_H_

#include <string>
#include <optional>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/supports_user_data.h"

class ProfileIOS;

class JatterTokenStorage : public base::SupportsUserData::Data {
 public:
  static JatterTokenStorage* GetOrCreate(ProfileIOS* profile);

  ~JatterTokenStorage() override;

  void SetTokens(const std::string& id_token, const std::string& refresh_token);
  void SetPrivateKey(const std::string& private_key);
  void SetPrivateKeySignature(const std::string& signature);

  std::optional<std::string> GetRawPrivateKey() const;
  // The Jatter user the tokens are for; empty until the web app signs in.
  const std::string& GetUid() const { return current_uid_; }

  // Runs `callback` after SetTokens(): a sign-in, another user, or a refresh.
  base::CallbackListSubscription AddTokensChangedCallback(
      base::RepeatingClosure callback);

  std::string GetIdToken() const;
  std::string GetRefreshToken() const;
  std::optional<std::string> GetPrivateKey() const;
  std::optional<std::string> GetPrivateKeySignature() const;

 private:
  explicit JatterTokenStorage(ProfileIOS* profile);

  void LoadFromPrefs();
  void SaveToPrefs();
  void SaveEncryptionPairToPrefs();
  std::string ExtractUidFromToken(const std::string& id_token) const;

  raw_ptr<ProfileIOS> profile_;
  std::string id_token_;
  std::string refresh_token_;
  std::string current_uid_;
  std::string key_owner_uid_;

  std::optional<std::string> private_key_;
  std::optional<std::string> signature_;

  base::RepeatingClosureList tokens_changed_callbacks_;
};

#endif  // IOS_CHROME_BROWSER_JATTER_JATTER_TOKEN_STORAGE_H_