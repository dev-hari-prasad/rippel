// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_OMNIBOX_RIPPLE_UBLOCK_ICON_H_
#define CHROME_BROWSER_RIPPLE_OMNIBOX_RIPPLE_UBLOCK_ICON_H_

#include "ui/gfx/vector_icon_types.h"

namespace ripple {

// Monochrome uBlock Origin mark: the outlined shield used by Chromium's
// shield icons with a "μ" inside. Drawn in the omnibox icon color, so it
// follows the browser theme like every other location bar icon.
extern const gfx::VectorIcon kRippleUBlockIcon;
extern const gfx::VectorIcon kRippleUBlockFilledIcon;

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_OMNIBOX_RIPPLE_UBLOCK_ICON_H_
