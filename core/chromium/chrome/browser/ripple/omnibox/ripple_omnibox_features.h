// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_OMNIBOX_RIPPLE_OMNIBOX_FEATURES_H_
#define CHROME_BROWSER_RIPPLE_OMNIBOX_RIPPLE_OMNIBOX_FEATURES_H_

#include "base/feature_list.h"

namespace ripple {

// Shows the built-in content blocker (uBlock Origin, a component extension)
// as a themed icon at the right end of the address bar, like Brave Shields,
// instead of as a pinned toolbar extension. chrome://flags/#ripple-omnibox-adblock
BASE_DECLARE_FEATURE(kRippleOmniboxAdblock);

inline constexpr char kRippleOmniboxAdblockFlagName[] = "ripple-omnibox-adblock";

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_OMNIBOX_RIPPLE_OMNIBOX_FEATURES_H_
