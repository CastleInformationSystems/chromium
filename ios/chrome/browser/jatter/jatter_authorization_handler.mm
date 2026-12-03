#include "ios/chrome/browser/jatter/jatter_authorization_handler.h"

#import <Foundation/Foundation.h>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#import "ios/chrome/browser/jatter/jatter_firebase_client.h"
#import "ios/chrome/browser/jatter/jatter_firebase_client_factory.h"
#include "ios/chrome/browser/jatter/jatter_environment.h"
#include "ios/chrome/browser/jatter/jatter_token_storage.h"
#include "ios/chrome/browser/shared/model/profile/profile_ios.h"
#include "ios/web/public/web_state.h"
#include "url/gurl.h"
#include "url/origin.h"

// Manually initialize the WebStateUserData key
const int JatterAuthorizationHandler::kUserDataKey = 0;

JatterAuthorizationHandler::JatterAuthorizationHandler(web::WebState* web_state,
                                                       ProfileIOS* profile)
    : web_state_(web_state), profile_(profile) {
#ifndef JATTER_PRODUCTION_MODE
  NSLog(@"[JatterAuth] HANDLER CREATED! If you see this, the C++ is attached to the tab.");
#endif
  web_state_->AddObserver(this);
}

JatterAuthorizationHandler::~JatterAuthorizationHandler() {
  if (web_state_) {
    web_state_->RemoveObserver(this);
  }
}

void JatterAuthorizationHandler::WebStateDestroyed(web::WebState* web_state) {
  web_state_->RemoveObserver(this);
  web_state_ = nullptr;
}

void JatterAuthorizationHandler::OnJsMessageReceived(
    const base::Value& message,
    const GURL& page_url,
    bool has_user_gesture,
    bool is_main_frame) {
#ifndef JATTER_PRODUCTION_MODE  
  LOG(INFO) << "[JatterAuth] JS Message intercepted from URL: " << page_url.spec();
  NSLog(@"[JatterAuth] JS MESSAGE RECEIVED!");
#endif
  // The bridge is injected into every frame of every page, so only the Jatter
  // web app of this build (jatter::kAppUrl's origin), in a main frame, may
  // sign the browser in or give it a key. Each origin keeps its own Firebase
  // user, so a page of any other origin (another environment's app, or a site
  // that mints a custom token for a user of its own) would move the browser to
  // a user the new tab page isn't, and its history and analytics with it.
  if (!is_main_frame ||
      !url::Origin::Create(page_url).IsSameOriginWith(
          url::Origin::Create(GURL(jatter::kAppUrl)))) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(WARNING) << "[JatterAuth] Ignoring a message from " << page_url.spec()
                 << (is_main_frame ? "" : " (a subframe)") << ", which isn't "
                 << jatter::kAppUrl;
#endif
    return;
  }

  if (!message.is_dict()) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(WARNING) << "[JatterAuth] Aborting: JS message is not a dictionary.";
#endif
    return;
  }

  const std::string* command = message.GetDict().FindString("command");
  if (!command) {
#ifndef JATTER_PRODUCTION_MODE
    LOG(WARNING) << "[JatterAuth] Aborting: JS message missing 'command' key.";
#endif
    return;
  }
#ifndef JATTER_PRODUCTION_MODE
  LOG(INFO) << "[JatterAuth] Processing command: " << *command;
#endif
  
  if (*command == "jatterAuth.sendToken") {
    const std::string* token = message.GetDict().FindString("token");
    if (token) {
#ifndef JATTER_PRODUCTION_MODE
      // Masking the raw token for security, logging the length for debugging
      NSLog(@"[JatterAuth] Token received (length: %zu)", token->length());
      LOG(INFO) << "[JatterAuth] SUCCESS: Extracted token from JS payload.";
#endif
      // The profile's client exchanges the token, so the exchange completes
      // even once this web state is gone (the first run's closes as it ends).
      // Incognito profiles have none, so their pages can't change the user.
      if (JatterFirebaseClient* client =
              JatterFirebaseClientFactory::GetForProfile(profile_)) {
        client->SignInWithCustomToken(profile_, *token);
      }
    } 
#ifndef JATTER_PRODUCTION_MODE
    else {
      LOG(ERROR) << "[JatterAuth] FAILED: 'sendToken' command received, but 'token' key is missing!";
    }
#endif
  }
  else if (*command == "jatterAuth.sendPrivateKey") {
    const std::string* pk = message.GetDict().FindString("privateKey");
    if (pk) {
#ifndef JATTER_PRODUCTION_MODE
      NSLog(@"[JatterAuth] Received private key (length: %zu). Storing via OSCrypt...", pk->length());
#endif
      if (web_state_) {
        ProfileIOS* profile = ProfileIOS::FromBrowserState(web_state_->GetBrowserState());
        // Route to JatterTokenStorage to match desktop architecture
        if (profile) {
          JatterTokenStorage::GetOrCreate(profile)->SetPrivateKey(*pk);
#ifndef JATTER_PRODUCTION_MODE
          LOG(INFO) << "[JatterAuth] Successfully routed private key to JatterTokenStorage.";
#endif
        }
      }
    }
  } 
  else if (*command == "jatterAuth.sendPrivateKeySignature") {
    const std::string* signature = message.GetDict().FindString("signature");
    if (signature) {
#ifndef JATTER_PRODUCTION_MODE
      NSLog(@"[JatterAuth] Received private key signature (length: %zu). Pairing in OSCrypt...", signature->length());
#endif
      if (web_state_) {
        ProfileIOS* profile = ProfileIOS::FromBrowserState(web_state_->GetBrowserState());
        if (profile) {
          JatterTokenStorage::GetOrCreate(profile)->SetPrivateKeySignature(*signature);
#ifndef JATTER_PRODUCTION_MODE
          LOG(INFO) << "[JatterAuth] Successfully routed signature to JatterTokenStorage.";
#endif
        }
      }
    }
  }
#ifndef JATTER_PRODUCTION_MODE 
  else {
    LOG(WARNING) << "[JatterAuth] Unknown command received: " << *command;
  }
#endif
}
