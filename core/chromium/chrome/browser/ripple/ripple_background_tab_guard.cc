// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/ripple_background_tab_guard.h"

#include "chrome/browser/ripple/ripple_agent_tab_registry.h"

namespace ripple {

// static
bool RippleBackgroundTabGuard::ShouldSuppressActivation(
    const content::WebContents* contents) {
  auto metadata = RippleAgentTabRegistry::GetInstance()->GetMetadata(contents);
  return metadata.has_value() && metadata->background_locked;
}

// static
bool RippleBackgroundTabGuard::ShouldSuppressPopupRaise(
    const content::WebContents* source_contents) {
  return ShouldSuppressActivation(source_contents);
}

}  // namespace ripple
