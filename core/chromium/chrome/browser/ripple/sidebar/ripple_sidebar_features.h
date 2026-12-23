// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SIDEBAR_FEATURES_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SIDEBAR_FEATURES_H_

#include "base/feature_list.h"

namespace ripple {

// The Arc/Zen/Dia style vertical sidebar: vertical tabs by default, plus a
// Spaces switcher, a Clear button and a new-space button in the sidebar
// footer. Exposed as chrome://flags/#ripple-sidebar.
BASE_DECLARE_FEATURE(kRippleSidebar);

inline constexpr char kRippleSidebarFlagName[] = "ripple-sidebar";

// Whether the Ripple sidebar is on.
bool IsRippleSidebarEnabled();

// Whether Spaces can be shown. Spaces are Ripple (Brave) containers (one
// storage partition each), so they require containers::features::kContainers
// as well.
bool IsRippleSpacesEnabled();

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SIDEBAR_FEATURES_H_
