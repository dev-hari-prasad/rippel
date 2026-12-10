// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_RIPPLE_VIEWPORT_OVERRIDE_H_
#define CHROME_BROWSER_RIPPLE_RIPPLE_VIEWPORT_OVERRIDE_H_

#include "ui/gfx/geometry/size.h"

namespace content {
class WebContents;
}

namespace ripple {

// Default virtual viewport dimensions for silent background agent tabs.
inline constexpr int kAgentViewportWidth = 1440;
inline constexpr int kAgentViewportHeight = 900;

// Forces background agent-owned WebContents to lay out and paint at a locked
// 1440x900 viewport regardless of physical window resizing.
class RippleViewportOverride {
 public:
  static bool ShouldApplyFixedViewport(const content::WebContents* contents);
  static gfx::Size GetFixedViewportSize();
  static gfx::Size ResolveViewportSize(const content::WebContents* contents,
                                       const gfx::Size& physical_size);
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_RIPPLE_VIEWPORT_OVERRIDE_H_
