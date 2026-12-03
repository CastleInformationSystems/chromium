// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/rag_ingestion/rag_ingestion_anon_loader.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/rag_ingestion/rag_ingestion_page_extraction.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/web_contents.h"
#include "net/http/http_response_headers.h"
#include "third_party/blink/public/common/web_preferences/web_preferences.h"

using rag_ingestion::AnonLoadOutcome;

AnonPageLoader::AnonPageLoader(Profile* profile,
                               const content::StoragePartitionConfig& partition,
                               const GURL& url,
                               Callback callback)
    : profile_(profile),
      partition_(partition),
      url_(url),
      callback_(std::move(callback)) {}

AnonPageLoader::~AnonPageLoader() {
  // Destroying the page cancels a navigation still under way, and that
  // reports to the page's observers: stop observing first, while this loader
  // is still whole.
  finished_ = true;
  Observe(nullptr);
  extractor_.reset();
  contents_.reset();
}

void AnonPageLoader::Start() {
  // A partition of the main profile rather than an off-the-record profile:
  // it has none of the user's cookies or storage, and needs no profile of its
  // own to be created and destroyed.
  scoped_refptr<content::SiteInstance> site_instance =
      content::SiteInstance::CreateForFixedStoragePartition(profile_, url_,
                                                            partition_);

  content::WebContents::CreateParams create_params(profile_,
                                                   std::move(site_instance));
  create_params.initially_hidden = true;
  create_params.is_never_composited = true;
  contents_ = content::WebContents::Create(create_params);
  contents_->SetAudioMuted(true);
  blink::web_pref::WebPreferences prefs =
      contents_->GetOrCreateWebPreferences();
  prefs.hide_scrollbars = true;
  contents_->SetWebPreferences(prefs);

  Observe(contents_.get());

  timeout_.Start(FROM_HERE, kTimeout,
                 base::BindOnce(&AnonPageLoader::OnTimeout,
                                base::Unretained(this)));

  contents_->GetController().LoadURLWithParams(
      content::NavigationController::LoadURLParams(url_));
}

void AnonPageLoader::AppendToChain(const GURL& url) {
  if (result_.url_chain.empty() || result_.url_chain.back() != url) {
    result_.url_chain.push_back(url);
  }
}

void AnonPageLoader::DidFinishNavigation(content::NavigationHandle* handle) {
  if (finished_ || !handle->IsInPrimaryMainFrame()) {
    return;
  }

  if (!handle->HasCommitted()) {
    // The first load went nowhere: a download, a 204, a blocked request.
    if (result_.http_status == 0 && result_.url_chain.empty()) {
      Finish(AnonLoadOutcome::kFailed);
    }
    return;
  }

  // Client-side routes count: an app that pushes /login to anonymous
  // visitors says as much as a server redirect.
  if (handle->IsSameDocument()) {
    AppendToChain(handle->GetURL());
    return;
  }

  // A new document: server redirects, then where it landed. A client-side
  // redirect (location.href = ...) comes here again.
  for (const GURL& hop : handle->GetRedirectChain()) {
    AppendToChain(hop);
  }
  AppendToChain(handle->GetURL());

  extractor_.reset();
  result_.http_status = 0;
  result_.www_authenticate = false;
  result_.bot_protection = rag_ingestion::BotProtection::kNone;
  if (const net::HttpResponseHeaders* headers = handle->GetResponseHeaders()) {
    result_.http_status = headers->response_code();
    result_.www_authenticate = headers->HasHeader("www-authenticate");
    result_.bot_protection = rag_ingestion::DetectBotProtection(*headers);
  }

  if (handle->IsErrorPage()) {
    // An empty 401 or 404 still tells its status; a network error doesn't.
    Finish(result_.http_status ? AnonLoadOutcome::kNoText
                               : AnonLoadOutcome::kFailed);
  }
}

void AnonPageLoader::DOMContentLoaded(content::RenderFrameHost* frame) {
  if (finished_ || frame != contents_->GetPrimaryMainFrame()) {
    return;
  }
  extractor_ = std::make_unique<rag_ingestion::PageExtractor>(
      frame, base::BindOnce(&AnonPageLoader::OnExtracted,
                            weak_factory_.GetWeakPtr()));
  extractor_->Start();
}

void AnonPageLoader::PrimaryMainFrameRenderProcessGone(
    base::TerminationStatus status) {
  Finish(result_.http_status ? AnonLoadOutcome::kNoText
                             : AnonLoadOutcome::kFailed);
}

void AnonPageLoader::OnExtracted(
    std::optional<rag_ingestion::PageSignals> signals) {
  if (finished_) {
    return;
  }
  if (!signals) {
    // The document went away, most likely for a client-side redirect: wait
    // for the next one, or the timeout.
    return;
  }
  result_.signals = std::move(*signals);
  Finish(AnonLoadOutcome::kLoaded);
}

void AnonPageLoader::OnTimeout() {
  Finish(result_.http_status ? AnonLoadOutcome::kNoText
                             : AnonLoadOutcome::kFailed);
}

void AnonPageLoader::Finish(AnonLoadOutcome outcome) {
  if (finished_) {
    return;
  }
  finished_ = true;
  result_.outcome = outcome;
  timeout_.Stop();
  extractor_.reset();
  Observe(nullptr);
  // Posted: this may run inside one of the WebContents' observer calls, where
  // its owner can't delete it. The owner deletes the page as soon as this
  // runs.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&AnonPageLoader::RunCallback,
                                weak_factory_.GetWeakPtr()));
}

void AnonPageLoader::RunCallback() {
  if (callback_) {
    std::move(callback_).Run(std::move(result_));
  }
}
