#include "chrome/browser/jatter/jatter_token_storage.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/base64url.h"
#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/test/task_environment.h"
#include "base/test/test_future.h"
#include "base/types/expected.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/jatter/encryption/jatter_encryptor.h"
#include "chrome/common/pref_names.h"
#include "components/os_crypt/async/browser/key_provider.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/browser/test_key_provider.h"
#include "components/os_crypt/async/browser/test_utils.h"
#include "components/os_crypt/async/common/algorithm.mojom.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/testing_pref_service.h"
#include "testing/gtest/include/gtest/gtest.h"

#if BUILDFLAG(IS_MAC)
#include "base/test/scoped_command_line.h"
#include "components/os_crypt/async/browser/keychain_key_provider.h"
#include "components/os_crypt/common/os_crypt_switches.h"
#endif

#if BUILDFLAG(IS_POSIX) && !BUILDFLAG(IS_APPLE)
#include "components/os_crypt/async/browser/posix_key_provider.h"
#endif

namespace {

using os_crypt_async::Encryptor;
using os_crypt_async::KeyProvider;
using os_crypt_async::OSCryptAsync;

using Providers = std::vector<
    std::pair<OSCryptAsync::Precedence, std::unique_ptr<KeyProvider>>>;

// Two 32-byte keys, base64 encoded as the web app sends them.
constexpr char kPrivateKey[] = "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8=";
constexpr char kOtherPrivateKey[] =
    "ICEiIyQlJicoKSorLC0uLzAxMjM0NTY3ODk6Ozw9Pj8=";

// The pair that the M147 golden values below encrypt.
constexpr char kM147PrivateKey[] = "TTE0NyBwcml2YXRlIGtleQ==";
constexpr char kM147Signature[] = "m147-signature";

std::string FakeIdToken(const std::string& uid) {
  std::string payload;
  base::Base64UrlEncode(base::StrCat({R"({"user_id":")", uid, R"("})"}),
                        base::Base64UrlEncodePolicy::OMIT_PADDING, &payload);
  return base::StrCat({"header.", payload, ".signature"});
}

std::string SignatureFor(const std::string& private_key) {
  std::string decoded_key;
  CHECK(base::Base64Decode(private_key, &decoded_key));
  return JatterEncryptor::DeriveSignature(decoded_key);
}

// Reports its key as temporarily unavailable, as the Keychain provider does
// when the user denies access.
class UnavailableKeyProvider : public KeyProvider {
 public:
  void GetKey(KeyCallback callback) override {
    std::move(callback).Run(
        "v10", base::unexpected(KeyError::kTemporarilyUnavailable));
  }
  bool UseForEncryption() override { return false; }
};

// Exposes DetachFromPrefs(), which the Profile glue calls when the profile is
// about to be destroyed.
class DetachableTokenStorage : public JatterTokenStorage {
 public:
  DetachableTokenStorage(PrefService* prefs, OSCryptAsync* os_crypt_async)
      : JatterTokenStorage(prefs, os_crypt_async) {}
  using JatterTokenStorage::DetachFromPrefs;
};

class JatterTokenStorageTest : public testing::Test {
 protected:
  JatterTokenStorageTest() {
    prefs_.registry()->RegisterDictionaryPref(
        prefs::kJatterAuthenticationToken);
  }

  scoped_refptr<Encryptor> GetEncryptor() {
    base::test::TestFuture<scoped_refptr<Encryptor>> future;
    os_crypt_->GetInstance(future.GetCallback());
    return future.Take();
  }

  const base::DictValue& Stored() {
    return prefs_.GetDict(prefs::kJatterAuthenticationToken);
  }

  // Stores `uid`'s tokens and key pair, as JatterTokenStorage does.
  void Store(const std::string& uid,
             const std::string& encoded_private_key,
             std::optional<std::string> encoded_signature) {
    base::DictValue dict;
    dict.Set("id_token", FakeIdToken(uid));
    dict.Set("refresh_token", "refresh-" + uid);
    dict.Set("enc_private_key", encoded_private_key);
    if (encoded_signature) {
      dict.Set("enc_signature", *encoded_signature);
    }
    dict.Set("key_owner_uid", uid);
    prefs_.SetDict(prefs::kJatterAuthenticationToken, std::move(dict));
  }

  static std::string Encrypt(const Encryptor& encryptor,
                             const std::string& plaintext) {
    std::string ciphertext;
    CHECK(encryptor.EncryptString(plaintext, &ciphertext));
    return base::Base64Encode(ciphertext);
  }

  std::optional<std::string> StoredPlaintext(const Encryptor& encryptor,
                                             std::string_view field) {
    const std::string* encoded = Stored().FindString(field);
    std::string ciphertext;
    std::string plaintext;
    if (!encoded || !base::Base64Decode(*encoded, &ciphertext) ||
        !encryptor.DecryptString(ciphertext, &plaintext)) {
      return std::nullopt;
    }
    return plaintext;
  }

  // Loads the M147 pair from `encoded_private_key` and `encoded_signature`
  // with `providers`.
  void ExpectM147PairLoads(Providers providers,
                           const std::string& encoded_private_key,
                           const std::string& encoded_signature) {
    OSCryptAsync os_crypt(std::move(providers));
    Store("alice", encoded_private_key, encoded_signature);

    auto storage = JatterTokenStorage::CreateForTesting(&prefs_, &os_crypt);
    task_environment_.RunUntilIdle();

    EXPECT_EQ(storage->GetPrivateKey(), kM147PrivateKey);
    EXPECT_EQ(storage->GetPrivateKeySignature(), kM147Signature);
  }

  base::test::TaskEnvironment task_environment_;
  TestingPrefServiceSimple prefs_;
  // Vends its Encryptor asynchronously, like the browser's.
  std::unique_ptr<OSCryptAsync> os_crypt_ =
      os_crypt_async::GetTestOSCryptAsyncForTesting();
};

TEST_F(JatterTokenStorageTest, LoadsTokensAtOnceAndKeyPairWithEncryptor) {
  scoped_refptr<Encryptor> encryptor = GetEncryptor();
  Store("alice", Encrypt(*encryptor, kPrivateKey),
        Encrypt(*encryptor, SignatureFor(kPrivateKey)));

  auto storage = JatterTokenStorage::CreateForTesting(&prefs_, os_crypt_.get());

  EXPECT_EQ(storage->GetIdToken(), FakeIdToken("alice"));
  EXPECT_EQ(storage->GetRefreshToken(), "refresh-alice");
  EXPECT_EQ(storage->GetUid(), "alice");
  EXPECT_FALSE(storage->GetRawPrivateKey().has_value());

  task_environment_.RunUntilIdle();

  EXPECT_EQ(storage->GetPrivateKey(), kPrivateKey);
  EXPECT_EQ(storage->GetPrivateKeySignature(), SignatureFor(kPrivateKey));
}

TEST_F(JatterTokenStorageTest, KeepsPairSetBeforeEncryptorAndWritesItLater) {
  scoped_refptr<Encryptor> encryptor = GetEncryptor();
  auto storage = JatterTokenStorage::CreateForTesting(&prefs_, os_crypt_.get());

  storage->SetTokens(FakeIdToken("alice"), "refresh-alice");
  storage->SetPrivateKey(kPrivateKey);
  storage->SetPrivateKeySignature(SignatureFor(kPrivateKey));

  EXPECT_EQ(storage->GetPrivateKey(), kPrivateKey);
  EXPECT_EQ(storage->GetPrivateKeySignature(), SignatureFor(kPrivateKey));
  EXPECT_FALSE(Stored().contains("enc_private_key"));

  task_environment_.RunUntilIdle();

  EXPECT_EQ(storage->GetPrivateKey(), kPrivateKey);
  EXPECT_EQ(StoredPlaintext(*encryptor, "enc_private_key"), kPrivateKey);
  EXPECT_EQ(StoredPlaintext(*encryptor, "enc_signature"),
            SignatureFor(kPrivateKey));
  const std::string* owner = Stored().FindString("key_owner_uid");
  ASSERT_TRUE(owner);
  EXPECT_EQ(*owner, "alice");

  // The next run loads what was written.
  storage.reset();
  storage = JatterTokenStorage::CreateForTesting(&prefs_, os_crypt_.get());
  task_environment_.RunUntilIdle();
  EXPECT_EQ(storage->GetPrivateKey(), kPrivateKey);
}

TEST_F(JatterTokenStorageTest, KeySetBeforeEncryptorReplacesStoredPair) {
  scoped_refptr<Encryptor> encryptor = GetEncryptor();
  Store("alice", Encrypt(*encryptor, kOtherPrivateKey),
        Encrypt(*encryptor, SignatureFor(kOtherPrivateKey)));
  auto storage = JatterTokenStorage::CreateForTesting(&prefs_, os_crypt_.get());

  storage->SetPrivateKey(kPrivateKey);
  task_environment_.RunUntilIdle();

  // The stored signature belonged to the old key, so it is gone too.
  EXPECT_EQ(storage->GetRawPrivateKey(), kPrivateKey);
  EXPECT_FALSE(storage->GetPrivateKeySignature().has_value());
  EXPECT_EQ(StoredPlaintext(*encryptor, "enc_private_key"), kPrivateKey);
  EXPECT_FALSE(Stored().contains("enc_signature"));
}

TEST_F(JatterTokenStorageTest, TokenRefreshBeforeEncryptorKeepsStoredPair) {
  scoped_refptr<Encryptor> encryptor = GetEncryptor();
  Store("alice", Encrypt(*encryptor, kPrivateKey),
        Encrypt(*encryptor, SignatureFor(kPrivateKey)));
  auto storage = JatterTokenStorage::CreateForTesting(&prefs_, os_crypt_.get());

  storage->SetTokens(FakeIdToken("alice"), "refresh-2");
  task_environment_.RunUntilIdle();

  EXPECT_EQ(storage->GetPrivateKey(), kPrivateKey);
  EXPECT_EQ(StoredPlaintext(*encryptor, "enc_private_key"), kPrivateKey);
  EXPECT_EQ(StoredPlaintext(*encryptor, "enc_signature"),
            SignatureFor(kPrivateKey));
}

TEST_F(JatterTokenStorageTest, OtherUserBeforeEncryptorDropsStoredPairAtOnce) {
  scoped_refptr<Encryptor> encryptor = GetEncryptor();
  Store("alice", Encrypt(*encryptor, kPrivateKey),
        Encrypt(*encryptor, SignatureFor(kPrivateKey)));
  auto storage = JatterTokenStorage::CreateForTesting(&prefs_, os_crypt_.get());

  storage->SetTokens(FakeIdToken("bob"), "refresh-bob");

  EXPECT_FALSE(Stored().contains("enc_private_key"));
  EXPECT_FALSE(Stored().contains("enc_signature"));
  EXPECT_FALSE(Stored().contains("key_owner_uid"));

  task_environment_.RunUntilIdle();

  EXPECT_EQ(storage->GetUid(), "bob");
  EXPECT_FALSE(storage->GetRawPrivateKey().has_value());
  EXPECT_FALSE(Stored().contains("enc_private_key"));
}

TEST_F(JatterTokenStorageTest, SignatureBeforeEncryptorMustMatchStoredKey) {
  scoped_refptr<Encryptor> encryptor = GetEncryptor();
  Store("alice", Encrypt(*encryptor, kPrivateKey), std::nullopt);
  auto storage = JatterTokenStorage::CreateForTesting(&prefs_, os_crypt_.get());

  storage->SetPrivateKeySignature(SignatureFor(kOtherPrivateKey));
  task_environment_.RunUntilIdle();

  EXPECT_EQ(storage->GetRawPrivateKey(), kPrivateKey);
  EXPECT_FALSE(storage->GetPrivateKeySignature().has_value());
  EXPECT_FALSE(Stored().contains("enc_signature"));
}

TEST_F(JatterTokenStorageTest, SignatureBeforeEncryptorCompletesStoredKey) {
  scoped_refptr<Encryptor> encryptor = GetEncryptor();
  Store("alice", Encrypt(*encryptor, kPrivateKey), std::nullopt);
  auto storage = JatterTokenStorage::CreateForTesting(&prefs_, os_crypt_.get());

  storage->SetPrivateKeySignature(SignatureFor(kPrivateKey));
  task_environment_.RunUntilIdle();

  EXPECT_EQ(storage->GetPrivateKey(), kPrivateKey);
  EXPECT_EQ(StoredPlaintext(*encryptor, "enc_signature"),
            SignatureFor(kPrivateKey));
}

TEST_F(JatterTokenStorageTest, KeepsStoredPairThatThisRunCannotDecrypt) {
  Providers providers;
  providers.emplace_back(10u, std::make_unique<UnavailableKeyProvider>());
  OSCryptAsync unavailable(std::move(providers));
  const std::string stored_key = base::Base64Encode("v10-ciphertext");
  Store("alice", stored_key, stored_key);

  auto storage = JatterTokenStorage::CreateForTesting(&prefs_, &unavailable);
  storage->SetTokens(FakeIdToken("alice"), "refresh-2");
  task_environment_.RunUntilIdle();

  // No key in this run, but no sign-out, and the pair stays for a later run.
  EXPECT_EQ(storage->GetUid(), "alice");
  EXPECT_FALSE(storage->GetRawPrivateKey().has_value());
  const std::string* kept = Stored().FindString("enc_private_key");
  ASSERT_TRUE(kept);
  EXPECT_EQ(*kept, stored_key);

  // A new key replaces it. It can't be encrypted in this run, so it lives in
  // memory only.
  storage->SetPrivateKey(kPrivateKey);
  EXPECT_EQ(storage->GetRawPrivateKey(), kPrivateKey);
  EXPECT_FALSE(Stored().contains("enc_private_key"));
}

// Golden values written by M147's OSCrypt (sync), base64 encoded. Each is
// "v10" and the ciphertext of kM147PrivateKey or kM147Signature.

// os_crypt_win.cc: a 12-byte nonce, then AES-256-GCM with the key in Local
// State's os_crypt.encrypted_key, which 159's DPAPIKeyProvider reads. Here the
// key is 0x00..0x1f and the nonce 0xa0..0xab.
TEST_F(JatterTokenStorageTest, DecryptsM147WindowsFormat) {
  std::array<uint8_t, Encryptor::Key::kAES256GCMKeySize> key;
  for (size_t i = 0; i < key.size(); ++i) {
    key[i] = static_cast<uint8_t>(i);
  }
  Providers providers;
  providers.emplace_back(
      10u,
      std::make_unique<os_crypt_async::TestKeyProvider>(
          "v10", /*use_for_encryption=*/true,
          Encryptor::Key(key, os_crypt_async::mojom::Algorithm::kAES256GCM)));

  ExpectM147PairLoads(
      std::move(providers),
      "djEwoKGio6Slpqeoqaqrskw5HQuyQMgBCOvhXiKSsjnrLXz35n9RXK8SgZHULQOt4HmiUp5"
      "KwA==",
      "djEwoKGio6SlpqeoqaqriylIGmi4a9gMBPOmdR+R55U49M/L2sxWa0vKG4QZ");
}

#if BUILDFLAG(IS_POSIX) && !BUILDFLAG(IS_APPLE)
// os_crypt_posix.cc (Android): AES-128-CBC with a fixed key, which 159's
// PosixKeyProvider supplies.
TEST_F(JatterTokenStorageTest, DecryptsM147AndroidFormat) {
  Providers providers;
  providers.emplace_back(5u,
                         std::make_unique<os_crypt_async::PosixKeyProvider>());

  ExpectM147PairLoads(std::move(providers),
                      "djEw3eDyP+JDEUZZf3toHxFs+KivOwKfNclIg4EB0A53P/4=",
                      "djEwYLx9wwdaajFE0P40M41+lQ==");
}
#endif

#if BUILDFLAG(IS_MAC)
// os_crypt_mac.mm: AES-128-CBC with a key derived from the "Chromium Safe
// Storage" Keychain password (PBKDF2-HMAC-SHA1, "saltysalt", 1003 iterations),
// as 159's KeychainKeyProvider derives it. With --use-mock-keychain the
// password is "mock_password", in M147 and in 159.
TEST_F(JatterTokenStorageTest, DecryptsM147MacFormat) {
  base::test::ScopedCommandLine command_line;
  command_line.GetProcessCommandLine()->AppendSwitch(
      os_crypt::switches::kUseMockKeychain);
  Providers providers;
  providers.emplace_back(
      10u, std::make_unique<os_crypt_async::KeychainKeyProvider>());

  ExpectM147PairLoads(std::move(providers),
                      "djEwbCeUGfFyRtt0Q7pBBkYatdHKGs627IOOjhOSraI4ppQ=",
                      "djEwpHwSPseEj9PIN6rNV39gMQ==");
}
#endif

TEST_F(JatterTokenStorageTest, KeepsWorkingInMemoryAfterPrefsGoAway) {
  // The profile frees its prefs before the storage (its user data).
  auto prefs = std::make_unique<TestingPrefServiceSimple>();
  prefs->registry()->RegisterDictionaryPref(prefs::kJatterAuthenticationToken);
  auto storage =
      std::make_unique<DetachableTokenStorage>(prefs.get(), os_crypt_.get());
  storage->SetTokens(FakeIdToken("alice"), "refresh-alice");

  storage->DetachFromPrefs();
  prefs.reset();

  // Neither the setters nor the Encryptor's arrival touch the freed prefs.
  storage->SetTokens(FakeIdToken("bob"), "refresh-bob");
  storage->SetPrivateKey(kPrivateKey);
  storage->SetPrivateKeySignature(SignatureFor(kPrivateKey));
  task_environment_.RunUntilIdle();

  EXPECT_EQ(storage->GetUid(), "bob");
  EXPECT_EQ(storage->GetPrivateKey(), kPrivateKey);
}

}  // namespace
