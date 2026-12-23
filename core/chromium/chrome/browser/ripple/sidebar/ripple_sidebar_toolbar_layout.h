// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SIDEBAR_TOOLBAR_LAYOUT_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SIDEBAR_TOOLBAR_LAYOUT_H_

#include <vector>

#include "ui/base/class_property.h"
#include "ui/views/layout/proposed_layout.h"

namespace views {
class View;
}  // namespace views

namespace ripple {

// Set on the toolbar by the browser frame layout: the leading inset of the
// sidebar toolbar row (clear of the window controls), or -1 when the toolbar
// is a normal full-width row.
extern const ui::ClassProperty<int>* const kSidebarToolbarLeadingInsetKey;

// Set on the full-width top toolbar when a left vertical sidebar is visible:
// the sidebar's right edge in ToolbarView-local X coordinates, or -1 otherwise.
extern const ui::ClassProperty<int>* const kTopToolbarSidebarEdgeKey;

// Adjusts a full-width top toolbar layout so that:
//   [traffic lights] [toggle] ..... [←][→][⟳] |[ URL bar (total - sidebar) ] [ext][menu]
// Rescales live as the sidebar is resized or collapsed.
void ApplySidebarAlignedTopToolbarLayout(
    views::ProposedLayout& layout,
    const views::View* location_bar,
    const views::View* toggle_button,
    const views::View* back_button,
    const views::View* forward_button,
    const views::View* reload_button,
    int sidebar_edge_x);

// Height of the sidebar toolbar's first row, where the window controls sit.
inline constexpr int kSidebarToolbarRowOneHeight = 40;

// The toolbar laid out as the head of the Ripple sidebar, like Arc and Zen:
//
//   [traffic lights] [toggle] ......... [ext] [menu] [<] [>] [reload]
//   [ URL pill ................................................... ]
//
// |leading_inset| keeps row one clear of the window controls. The leading
// button is hidden if it does not fit. Trailing items are placed from right
// to left with |nav_buttons| rightmost; once an item does not fit, it and all
// remaining items to its left are hidden so navigation stays.
views::ProposedLayout CalculateSidebarToolbarLayout(
    const views::View* host,
    const views::View* location_bar,
    const views::View* leading_button,
    const std::vector<const views::View*>& nav_buttons,
    int leading_inset,
    const views::SizeBounds& bounds);

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SIDEBAR_TOOLBAR_LAYOUT_H_
