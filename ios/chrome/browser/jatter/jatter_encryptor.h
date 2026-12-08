#ifndef IOS_CHROME_BROWSER_JATTER_JATTER_ENCRYPTOR_H_
#define IOS_CHROME_BROWSER_JATTER_JATTER_ENCRYPTOR_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class JatterEncryptor {
 public:
  static std::string Encrypt(const std::string& plaintext, const std::string& decoded_key);
  static std::string EncryptWithIVForTesting(const std::string& plaintext, 
                                             const std::string& decoded_key, 
                                             const std::vector<uint8_t>& iv);
  static std::optional<std::string> Decrypt(const std::string& formatted_ciphertext, 
                                            const std::string& decoded_key);
  static std::string DeriveSignature(const std::string& decoded_key);

 private:
  static std::string ApplyPKCS7Padding(const std::string& unpadded);
  static std::optional<std::string> StripPKCS7Padding(const std::string& padded);
};

#endif  // IOS_CHROME_BROWSER_JATTER_JATTER_ENCRYPTOR_H_
