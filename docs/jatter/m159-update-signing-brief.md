# Jatter M159: update responses need ML-DSA-44 signatures

**For:** whoever runs Jatter's update server (`/service/update2` on the staging and production Cloud Functions projects).
**From:** the browser team, during the Chromium 159 merge (December 2026).
**Needed by:** before the first Jatter M159 build reaches users. Until then, M159 builds can't update.
**Status (2026-12-11):** we have the public key and have built it into the browser, as key ID `ML-DSA-44-1`, for staging and production. The SHA-256 of its DER SubjectPublicKeyInfo is `ab89f44f9637bc223ca926fac7ea31c956a7645c5fbd0132bf728429ad13bdc9`. Please check that it's the key you sign with. Next is step 2 below.

## Summary

Jatter's updater verifies every update response with CUP (Client Update Protocol). Today the server signs responses with ECDSA P-256 ("key version 1"), and M147 builds embed the matching public key.

Chromium 159 removed ECDSA verification. Its clients accept only **ML-DSA-44** signatures (FIPS 204, post-quantum). So we need:

1. A Jatter ML-DSA-44 key pair, created and kept on the server side.
2. The server signs responses to M159 clients with it.
3. The server keeps signing responses to M147 clients with the current ECDSA key, indefinitely. Clients that never update keep using it.

We embed only the public key in the browser.

## What changes on the wire

The request is the same POST to `/service/update2`. Only the `cup2key` query parameter tells the two client generations apart:

| Client | `cup2key` value | Signature the client expects |
|---|---|---|
| M147 (today) | `1:<nonce>` | ECDSA P-256, as you sign today. No change. |
| M159 | `ML-DSA-44-<version>:<nonce>` | ML-DSA-44, described below |

- `<nonce>` is 43 characters of base64url (a 256-bit random value, no padding). Treat it as opaque.
- `cup2hreq` is still sent. It's for debugging only: compute the request hash yourself from the body you received.
- If `cup2key` names a key you don't have, return an HTTP error, as the protocol requires.

## Signing an M159 response

The steps match your ECDSA signing except for the signature algorithm and its encoding. All hashes are SHA-256, and each is used as its 32 raw bytes.

1. `request_hash = SHA-256(request body)`, the body as you received it.
2. `response_hash = SHA-256(response body)`. Use the same response bytes you hash for the ECDSA signature today.
3. `message = SHA-256(request_hash ‖ response_hash ‖ cup2key)`. Here `cup2key` is the parameter's value as UTF-8, exactly as sent, e.g. `ML-DSA-44-1:3q2-7w…`.
4. `signature = ML-DSA-44.Sign(private_key, message)`:
   - **pure ML-DSA** (FIPS 204's ML-DSA.Sign), **not** HashML-DSA;
   - with an **empty context string**;
   - over the 32-byte `message` itself.
   - Hedged (randomized) or deterministic signing both verify.
5. Send the header `X-Cup-Server-Proof: <signature in hex>:<request_hash in hex>`, both in lowercase hex.
   - The signature is the raw 2,420-byte ML-DSA-44 signature, so 4,840 hex characters.
   - Any other length is rejected.
   - The client falls back to `ETag` (`W/"sig:hash"` or `sig:hash`) only if `X-Cup-Server-Proof` is missing.

The client accepts the response only if two checks pass:

- The hash in the header equals the request hash the client computed.
- The signature verifies over `message`.

The client side is `components/client_update_protocol/cup.cc` in the Chromium 159 tree (`Cup::ValidateResponse`).

## The key

- **Generate it where it will live:** your KMS or secret manager, or with a FIPS 204 implementation (for example OpenSSL 3.5 or later: `openssl genpkey -algorithm ML-DSA-44`). The private key must never be sent to us, attached to a ticket, or committed to any repository.
- **Choose a version number:** a positive integer. We suggest `1`. It's the first Jatter ML-DSA key, and its key ID `ML-DSA-44-1` can't be confused with the ECDSA key `1`.
- **Send us the public key** in DER SubjectPublicKeyInfo form: 1,334 bytes, OID 2.16.840.1.101.3.4.3.17. Base64 or a file is fine. Include the version number. For example: `openssl pkey -in key.pem -pubout -outform DER`.
- **Staging and production:** M147 builds embed one ECDSA key for both. We'd do the same with one ML-DSA key. If you'd rather have one key per environment, send both public keys and say which is which; we'll embed the right one per build.

## What we need from you, in order

1. Create the key pair, and send us the public key (SPKI DER) and its version number.
2. On **staging**:
   - Add ML-DSA-44 signing for requests whose `cup2key` starts with `ML-DSA-44-<version>:`.
   - Keep ECDSA signing for `1:` requests unchanged.
3. Send us one signed exchange from staging: the request body, the `cup2key` value, the response body and the `X-Cup-Server-Proof` header. We'll check it against the browser's own verifier before building with the key.
4. Once we confirm, deploy the same to **production**, before the first M159 release.

## What we do on the browser side

- Embed the public key and version.
- Use them **only** for requests to Jatter's update server. Chromium also downloads browser components from Google's update server (certificate revocation lists, Widevine and others) through the same code, verified with Google's key. M147 used Jatter's key for those requests too, so their signature checks have likely been failing. M159 will keep Google's key for Google's server.
- Test end to end: an M159 staging build must update from the staging server, and an M147 build must keep updating from it too.

## Related and urgent: the package-signing key is in the repository

The RSA-4096 private key that signs Jatter's Windows update package is committed, unencrypted, in the browser repository:

- **Where:** `chrome/installer/mini_installer/codesign/jatter_update_key.pkcs8.der`, since M147. It's in the GitHub history.
- **What it does:** it wraps `mini_installer.exe` into `mini_installer.crx3`. Jatter's updater accepts packages signed with it as genuinely from Jatter.
- **Why it matters:** anyone who can read the repository can sign an update package that Jatter's updater will accept.

We recommend treating the key as exposed and replacing it:

1. Generate a new package-signing key in your signing infrastructure, outside the repository.
2. Sign packages in the release pipeline.
   - A CRX3 package can carry several signatures, so sign with both keys while M147 clients remain: they trust only the old key.
3. We add the new key's hash to the browser's package verifier in M159.
4. We remove the old key's hash once M147 is gone.
5. We remove the file from the repository. Removing it doesn't undo the exposure; only replacing the key does.

Please tell us who owns package signing, if that isn't you.
