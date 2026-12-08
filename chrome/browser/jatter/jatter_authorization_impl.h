#ifndef JATTER_AUTHORIZATION_IMPL_H_
#define JATTER_AUTHORIZATION_IMPL_H_

#include "base/memory/self_deleting.h"
#include "chrome/browser/jatter/jatter.mojom.h"
#include "content/public/browser/document_service.h"
#include "content/public/browser/render_frame_host.h"
#include "mojo/public/cpp/bindings/receiver.h"

class JatterAuthorizationImpl : public content::DocumentService<jatter::mojom::JatterAuthorization> {
 public:
  // Create with base::MakeSelfDeleting. The object deletes itself with its
  // document or its connection (see content::DocumentService).
  JatterAuthorizationImpl(
      content::RenderFrameHost& render_frame_host,
      mojo::PendingReceiver<jatter::mojom::JatterAuthorization> receiver,
      base::SelfDeletingPassKey key);

  void SendAuthToken(const std::string& token) override;
  void SendPrivateKey(const std::string& private_key) override;
  void SendPrivateKeySignature(const std::string& signature) override;

 private:
  ~JatterAuthorizationImpl() override;

  // Whether the caller is the Jatter web app of this build (jatter::kAppUrl's
  // origin) in a main frame. Only it may sign the browser in or give it a key.
  bool IsFromJatterApp();
};

#endif  // JATTER_AUTHORIZATION_IMPL_H_
