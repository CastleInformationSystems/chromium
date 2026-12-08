#include "chrome/browser/jatter/jatter_authorization_impl.h"

#include "base/logging.h"
#include "chrome/browser/jatter/jatter_environment.h"
#include "chrome/browser/jatter/jatter_firebase_client.h"
#include "chrome/browser/jatter/jatter_firebase_client_factory.h"
#include "chrome/browser/jatter/jatter_token_storage.h"
#include "chrome/browser/profiles/profile.h"
#include "url/gurl.h"
#include "url/origin.h"

JatterAuthorizationImpl::JatterAuthorizationImpl(
    content::RenderFrameHost& rfh,
    mojo::PendingReceiver<jatter::mojom::JatterAuthorization> receiver,
    base::SelfDeletingPassKey key)
    : content::DocumentService<jatter::mojom::JatterAuthorization>(
          rfh,
          std::move(receiver),
          key) {}

JatterAuthorizationImpl::~JatterAuthorizationImpl() = default;

bool JatterAuthorizationImpl::IsFromJatterApp() {
  // The renderer injects the bridge only on Jatter's hosts, but this side is
  // the one to trust. Each origin keeps its own Firebase user, so a page of
  // any other origin (another environment's app, or a site that mints a
  // custom token for a user of its own) would move the browser to a user the
  // new tab page isn't, and its history and analytics with it.
  if (render_frame_host().GetParentOrOuterDocument()) {
    return false;
  }
  if (!origin().IsSameOriginWith(url::Origin::Create(GURL(jatter::kAppUrl)))) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(WARNING) << "[JatterAuth] Ignoring a call from " << origin()
                 << ", which isn't " << jatter::kAppUrl;
#endif
    return false;
  }
  return true;
}

void JatterAuthorizationImpl::SendAuthToken(const std::string& token) {
  if (!IsFromJatterApp()) {
    return;
  }
#ifndef JATTER_PRODUCTION_MODE
  // Safe logging: Only log that it was received and its size, NEVER the token itself.
  LOG(INFO) << "[JatterAuth] Received Firebase auth token from JS (length: "
            << token.length() << "). Initiating custom token request...";
#endif
  Profile* profile =
      Profile::FromBrowserContext(render_frame_host().GetBrowserContext());
  // The profile's client exchanges the token, so the exchange completes even
  // once this page is gone. Incognito and guest profiles have none, so their
  // pages can't change the profile's user.
  if (auto* client = JatterFirebaseClientFactory::GetForProfile(profile)) {
    client->SignInWithCustomToken(token);
  }
}

void JatterAuthorizationImpl::SendPrivateKey(const std::string& private_key) {
  if (!IsFromJatterApp()) {
    return;
  }
#ifndef JATTER_PRODUCTION_MODE
  LOG(INFO) << "[JatterAuth] Received Jatter private key from JS (length: "
            << private_key.length() << "). Storing via OSCrypt...";
#endif

  Profile* profile = Profile::FromBrowserContext(render_frame_host().GetBrowserContext());
  if (profile) {
    JatterTokenStorage::GetOrCreate(profile)->SetPrivateKey(private_key);
  }
}

void JatterAuthorizationImpl::SendPrivateKeySignature(const std::string& signature) {
  if (!IsFromJatterApp()) {
    return;
  }
#ifndef JATTER_PRODUCTION_MODE
  LOG(INFO) << "[JatterAuth] Received private key signature from JS (length: "
            << signature.length() << "). Pairing with key in OSCrypt...";
#endif

  Profile* profile = Profile::FromBrowserContext(render_frame_host().GetBrowserContext());
  if (profile) {
    JatterTokenStorage::GetOrCreate(profile)->SetPrivateKeySignature(signature);
  }
}
