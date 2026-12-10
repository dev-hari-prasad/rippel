// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/ripple_password_protection_bridge.h"

#include "chrome/browser/ripple/ripple_agent_tab_registry.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace ripple {

// static
bool RipplePasswordProtectionBridge::IsVaultAllowedForContents(
    const content::WebContents* contents) {
  if (!contents || !contents->GetBrowserContext()) {
    return false;
  }
  if (contents->GetBrowserContext()->IsOffTheRecord()) {
    return false;
  }
  auto meta = RippleAgentTabRegistry::GetInstance()->GetMetadata(contents);
  if (meta.has_value() && meta->incognito) {
    return false;
  }
  return true;
}

// static
bool RipplePasswordProtectionBridge::VerifyExactOriginMatch(
    const content::WebContents* contents,
    const std::string& expected_origin) {
  if (!IsVaultAllowedForContents(contents)) {
    return false;
  }
  const url::Origin active_origin =
      url::Origin::Create(contents->GetLastCommittedURL());
  const url::Origin target_origin = url::Origin::Create(GURL(expected_origin));
  return !active_origin.opaque() && active_origin.IsSameOriginWith(target_origin);
}

}  // namespace ripple
