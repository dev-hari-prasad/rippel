// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/ripple_viewport_override.h"

#include "chrome/browser/ripple/ripple_agent_tab_registry.h"

namespace ripple {

// static
bool RippleViewportOverride::ShouldApplyFixedViewport(
    const content::WebContents* contents) {
  auto metadata = RippleAgentTabRegistry::GetInstance()->GetMetadata(contents);
  return metadata.has_value() && metadata->background_locked;
}

// static
gfx::Size RippleViewportOverride::GetFixedViewportSize() {
  return gfx::Size(kAgentViewportWidth, kAgentViewportHeight);
}

// static
gfx::Size RippleViewportOverride::ResolveViewportSize(
    const content::WebContents* contents,
    const gfx::Size& physical_size) {
  if (ShouldApplyFixedViewport(contents)) {
    return GetFixedViewportSize();
  }
  return physical_size;
}

}  // namespace ripple
