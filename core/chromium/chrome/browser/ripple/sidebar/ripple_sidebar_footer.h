// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SIDEBAR_FOOTER_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SIDEBAR_FOOTER_H_

class BrowserWindowInterface;

namespace views {
class FlexLayoutView;
class View;
}  // namespace views

namespace ripple {

// Hooks for the upstream VerticalTabStripBottomContainer, so its patch stays a
// few lines long.

// Adds the Spaces bar below the new tab button when Ripple Spaces are on.
// Returns the bar, or nullptr when the feature is off.
views::View* MaybeAddSpacesBar(views::FlexLayoutView* bottom_container,
                               BrowserWindowInterface* browser);

// Stacks the new tab row above the Spaces bar, Arc style, in both the expanded
// and the collapsed strip. Call instead of the upstream layout when
// MaybeAddSpacesBar() returned a bar.
void UpdateBottomContainerLayout(views::FlexLayoutView* bottom_container,
                                 views::View* new_tab_button,
                                 views::View* spaces_bar,
                                 bool collapsed);

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SIDEBAR_FOOTER_H_
