// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_sidebar_features.h"

#include "brave/components/containers/core/common/features.h"

namespace ripple {

BASE_FEATURE(kRippleSidebar, base::FEATURE_ENABLED_BY_DEFAULT);

bool IsRippleSidebarEnabled() {
  return base::FeatureList::IsEnabled(kRippleSidebar);
}

bool IsRippleSpacesEnabled() {
  // Spaces are Ripple (Brave) containers: one storage partition each.
  return IsRippleSidebarEnabled() &&
         base::FeatureList::IsEnabled(containers::features::kContainers);
}

}  // namespace ripple
