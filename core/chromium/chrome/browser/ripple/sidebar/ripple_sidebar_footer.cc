// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_sidebar_footer.h"

#include <memory>

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ripple/sidebar/ripple_sidebar_features.h"
#include "chrome/browser/ripple/sidebar/ripple_spaces_bar_view.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "ui/views/layout/flex_layout_types.h"
#include "ui/views/layout/flex_layout_view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_utils.h"

namespace ripple {

views::View* MaybeAddSpacesBar(views::FlexLayoutView* bottom_container,
                               BrowserWindowInterface* browser) {
  // Containers are per Profile and not offered off the record; app and popup
  // windows have no sidebar of their own.
  if (!IsRippleSpacesEnabled() || browser->GetProfile()->IsOffTheRecord() ||
      browser->GetType() != BrowserWindowInterface::TYPE_NORMAL) {
    return nullptr;
  }
  return bottom_container->AddChildView(
      std::make_unique<RippleSpacesBarView>(browser));
}

void UpdateBottomContainerLayout(views::FlexLayoutView* bottom_container,
                                 views::View* new_tab_button,
                                 views::View* spaces_bar,
                                 bool collapsed) {
  // Always a column: in Ripple sidebar mode, "+ New Tab" lives at the TOP of
  // the unpinned tabs list (matching Zen Browser), so hide the bottom
  // duplicate and let the Spaces bar sit cleanly at the bottom edge.
  bottom_container->SetOrientation(views::LayoutOrientation::kVertical);
  bottom_container->SetCrossAxisAlignment(views::LayoutAlignment::kStretch);

  new_tab_button->SetVisible(!IsRippleSidebarEnabled());
  const views::FlexSpecification preferred(
      views::LayoutOrientation::kVertical,
      views::MinimumFlexSizeRule::kPreferred,
      views::MaximumFlexSizeRule::kPreferred);
  new_tab_button->SetProperty(views::kFlexBehaviorKey, preferred);
  spaces_bar->SetProperty(
      views::kFlexBehaviorKey,
      views::FlexSpecification(views::LayoutOrientation::kVertical,
                               views::MinimumFlexSizeRule::kPreferred,
                               views::MaximumFlexSizeRule::kUnbounded));

  if (auto* bar = views::AsViewClass<RippleSpacesBarView>(spaces_bar)) {
    bar->SetCollapsed(collapsed);
  }
}

}  // namespace ripple
