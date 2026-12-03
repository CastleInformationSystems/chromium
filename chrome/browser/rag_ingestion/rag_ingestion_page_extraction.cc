// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/rag_ingestion/rag_ingestion_page_extraction.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "content/public/browser/render_frame_host.h"

namespace rag_ingestion {

namespace {

constexpr base::TimeDelta kProbeInterval = base::Milliseconds(400);
// About five seconds at most before the page is read as it is.
constexpr int kMaxProbes = 12;
// Text that is long enough settles after two quiet probes; short text (a
// shell still loading, a sign-in prompt) after four.
constexpr int kStableProbesForLongText = 2;
constexpr int kStableProbesForShortText = 4;
constexpr int64_t kLongTextLength = 200;
// Matches the cap in the extraction script.
constexpr int64_t kMaxTextLength = 200000;

// How much the text may change between probes and still count as settled:
// clocks, counters and carousels keep a page from ever being identical.
bool IsSettled(int64_t previous, int64_t current) {
  int64_t tolerance = std::max<int64_t>(20, previous / 100);
  return previous >= 0 && std::abs(current - previous) <= tolerance;
}

// Cheap, since textContent needs no layout, and blind to scripts and styles,
// so that an app shell with a large inline script but nothing rendered yet
// doesn't look settled.
constexpr char16_t kProbeScript[] = uR"JS((() => {
  const body = document.body;
  if (!body) return -1;
  let length = body.textContent.length;
  for (const el of body.querySelectorAll('script, style, noscript, template')) {
    length -= el.textContent.length;
  }
  return length;
})())JS";

// Reads the page once. innerText gives the text as rendered, the same way for
// both copies. Elements that might sign in or out are passed on for the
// classifier to judge, matched loosely here.
constexpr char16_t kExtractScript[] = uR"JS((() => {
  const MAX_TEXT = 200000, MAX_LINKS = 150, MAX_LINK_TEXT = 60;
  const body = document.body;
  let text = body ? (body.innerText || '') : '';
  if (text.length > MAX_TEXT) text = text.slice(0, MAX_TEXT);

  const visible = (el) => {
    const r = el.getBoundingClientRect();
    if (r.width < 2 || r.height < 2) return false;
    const s = getComputedStyle(el);
    return s.visibility !== 'hidden' && s.display !== 'none' &&
        parseFloat(s.opacity || '1') > 0.05;
  };
  let pw = false;
  const fields = document.querySelectorAll('input[type="password"]');
  for (let i = 0; i < fields.length && i < 20 && !pw; i++) {
    pw = visible(fields[i]);
  }

  const hrefRe = new RegExp([
    'log[-_]?(in|on|out|off)', 'sign[-_]?(in|on|out|off)', '/auth([/?#]|$)',
    'oauth', 'sso', 'saml', 'adfs', 'authwall', 'authori[sz]e',
    'authenticate', 'anmelden', 'abmelden', 'connexion', 'inloggen',
    'uitloggen', 'logowanie', 'wyloguj', 'okta\\.com', 'auth0\\.com',
    'onelogin\\.com', 'b2clogin', 'amazoncognito', 'appleid\\.apple',
    '//(accounts|login|signin|sso|auth|idp|id)\\.'].join('|'), 'i');
  const textRe = new RegExp([
    '(sign|log)\\s?(in|on|out|off)', 'login', 'logout', 'anmeld', 'abmeld',
    'einlog', 'auslog', 'connexion', 'connecter', 'sesión', 'entrar',
    'acceder', 'accedi', 'accesso', 'esci', 'sair', 'inloggen', 'uitloggen',
    'afmelden', 'zaloguj', 'wyloguj', 'logga', 'log ind', 'log ud',
    'logg inn', 'logg ut', 'kirjaudu', 'přihlásit', 'odhlásit',
    'bejelentkez', 'kijelentkez', 'giriş', 'çıkış', 'oturum', 'войти',
    'вход', 'выйти', 'выход', 'σύνδεση', 'αποσύνδεση', 'התחברות',
    'התנתקות', 'تسجيل', 'đăng', 'masuk', 'keluar', 'ระบบ', 'लॉग', 'ログ',
    'サイン', '登录', '登入', '登出', '退出', '로그'].join('|'), 'i');

  const links = [];
  const seen = new Set();
  const els = document.querySelectorAll(
      'a[href], button, [role="button"], [role="link"], [role="menuitem"], ' +
      'input[type="submit"], input[type="button"]');
  for (let i = 0; i < els.length && links.length < MAX_LINKS; i++) {
    const el = els[i];
    const href = typeof el.href === 'string' ? el.href : '';
    let t = (el.textContent || el.value || '').replace(/\s+/g, ' ').trim();
    if (!t) {
      t = (el.getAttribute('aria-label') || el.getAttribute('title') || '')
          .trim();
    }
    if (t.length > MAX_LINK_TEXT) t = '';
    if (!(href && hrefRe.test(href)) && !(t && textRe.test(t))) continue;
    const key = href + '\n' + t;
    if (seen.has(key)) continue;
    seen.add(key);
    links.push({h: href, t: t});
  }
  return {text: text, pw: pw, links: links};
})())JS";

}  // namespace

PageSignals ParsePageSignals(const base::Value& result) {
  PageSignals signals;
  const base::DictValue* dict = result.GetIfDict();
  if (!dict) {
    return signals;
  }
  if (const std::string* text = dict->FindString("text")) {
    signals.text = *text;
  }
  signals.password_visible = dict->FindBool("pw").value_or(false);
  if (const base::ListValue* links = dict->FindList("links")) {
    for (const base::Value& item : *links) {
      const base::DictValue* link = item.GetIfDict();
      if (!link) {
        continue;
      }
      const std::string* href = link->FindString("h");
      const std::string* text = link->FindString("t");
      signals.auth_links.push_back(
          {href ? *href : std::string(), text ? *text : std::string()});
    }
  }
  return signals;
}

PageExtractor::PageExtractor(content::RenderFrameHost* frame,
                             Callback callback)
    : document_(frame->GetWeakDocumentPtr()), callback_(std::move(callback)) {}

PageExtractor::~PageExtractor() = default;

void PageExtractor::Start() {
  Probe();
}

content::RenderFrameHost* PageExtractor::GetFrame() const {
  content::RenderFrameHost* frame = document_.AsRenderFrameHostIfValid();
  if (!frame || !frame->IsRenderFrameLive()) {
    return nullptr;
  }
  return frame;
}

void PageExtractor::Probe() {
  content::RenderFrameHost* frame = GetFrame();
  if (!frame) {
    Finish(std::nullopt);
    return;
  }
  ++probes_;
  frame->ExecuteJavaScriptInIsolatedWorld(
      kProbeScript,
      base::BindOnce(&PageExtractor::OnProbed, weak_factory_.GetWeakPtr()),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

void PageExtractor::OnProbed(base::Value result) {
  int64_t length = -1;
  if (result.is_int()) {
    length = result.GetInt();
  } else if (result.is_double()) {
    length = static_cast<int64_t>(result.GetDouble());
  }

  stable_probes_ = IsSettled(last_length_, length) ? stable_probes_ + 1 : 0;
  last_length_ = length;

  const bool settled =
      length > 0 && ((length >= kLongTextLength &&
                      stable_probes_ >= kStableProbesForLongText) ||
                     stable_probes_ >= kStableProbesForShortText);
  if (settled || length >= kMaxTextLength || probes_ >= kMaxProbes) {
    Extract();
    return;
  }
  timer_.Start(FROM_HERE, kProbeInterval,
               base::BindOnce(&PageExtractor::Probe, base::Unretained(this)));
}

void PageExtractor::Extract() {
  content::RenderFrameHost* frame = GetFrame();
  if (!frame) {
    Finish(std::nullopt);
    return;
  }
  frame->ExecuteJavaScriptInIsolatedWorld(
      kExtractScript,
      base::BindOnce(&PageExtractor::OnExtracted, weak_factory_.GetWeakPtr()),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

void PageExtractor::OnExtracted(base::Value result) {
  if (!result.is_dict()) {
    Finish(std::nullopt);
    return;
  }
  Finish(ParsePageSignals(result));
}

void PageExtractor::Finish(std::optional<PageSignals> signals) {
  timer_.Stop();
  // Posted, so that the owner can delete this extractor from its callback;
  // through a weak pointer, so that deleting it first cancels the callback.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&PageExtractor::RunCallback,
                                weak_factory_.GetWeakPtr(), std::move(signals)));
}

void PageExtractor::RunCallback(std::optional<PageSignals> signals) {
  if (callback_) {
    std::move(callback_).Run(std::move(signals));
  }
}

}  // namespace rag_ingestion
