// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_sidebar_toolbar_layout.h"

#include <algorithm>

#include "ui/gfx/geometry/rect.h"
#include "ui/views/view.h"

namespace ripple {

DEFINE_UI_CLASS_PROPERTY_KEY(int, kSidebarToolbarLeadingInsetKey, -1)
DEFINE_UI_CLASS_PROPERTY_KEY(int, kTopToolbarSidebarEdgeKey, -1)

namespace {

constexpr int kRowOneHeight = kSidebarToolbarRowOneHeight;
constexpr int kSidePadding = 10;
constexpr int kButtonGap = 2;
constexpr int kRowGap = 2;
constexpr int kBottomPadding = 8;

}  // namespace

views::ProposedLayout CalculateSidebarToolbarLayout(
    const views::View* host,
    const views::View* location_bar,
    const views::View* leading_button,
    const std::vector<const views::View*>& nav_buttons,
    int leading_inset,
    const views::SizeBounds& bounds) {
  views::ProposedLayout layout;
  const int width = bounds.width().is_bounded() ? bounds.width().value()
                                                : host->width();
  int x = std::max(leading_inset, kSidePadding);

  // Row one: the sidebar toggle right after the window controls, then the
  // other buttons right-aligned with navigation last, as in Arc.
  std::vector<const views::View*> trailing;
  std::vector<const views::View*> nav;
  for (const views::View* child : host->children()) {
    if (child == location_bar) {
      continue;
    }
    if (!child->GetVisible()) {
      layout.child_layouts.emplace_back(const_cast<views::View*>(child), false,
                                        gfx::Rect());
      continue;
    }
    if (child == leading_button) {
      const gfx::Size size = child->GetPreferredSize();
      const bool fits = x + size.width() <= width - kSidePadding;
      gfx::Rect child_bounds;
      if (fits) {
        child_bounds = gfx::Rect(x, (kRowOneHeight - size.height()) / 2,
                                 size.width(), size.height());
        x += size.width() + kButtonGap;
      }
      layout.child_layouts.emplace_back(const_cast<views::View*>(child), fits,
                                        child_bounds);
      continue;
    }
    if (std::ranges::find(nav_buttons, child) != nav_buttons.end()) {
      nav.push_back(child);
    } else {
      trailing.push_back(child);
    }
  }
  trailing.insert(trailing.end(), nav.begin(), nav.end());

  bool overflowed = false;
  int right = width - kSidePadding;
  for (auto it = trailing.rbegin(); it != trailing.rend(); ++it) {
    const views::View* child = *it;
    const gfx::Size size = child->GetPreferredSize();
    const bool fits = !overflowed && (right - size.width() >= x);
    gfx::Rect child_bounds;
    if (fits) {
      child_bounds = gfx::Rect(right - size.width(),
                               (kRowOneHeight - size.height()) / 2,
                               size.width(), size.height());
      right -= size.width() + kButtonGap;
    } else {
      overflowed = true;
    }
    layout.child_layouts.emplace_back(const_cast<views::View*>(child), fits,
                                      child_bounds);
  }

  // Row two: the URL pill across the sidebar.
  int height = kRowOneHeight;
  if (location_bar) {
    const int bar_height =
        location_bar->GetVisible() ? location_bar->GetPreferredSize().height()
                                   : 0;
    layout.child_layouts.emplace_back(
        const_cast<views::View*>(location_bar), location_bar->GetVisible(),
        gfx::Rect(kSidePadding, kRowOneHeight + kRowGap,
                  std::max(0, width - 2 * kSidePadding), bar_height));
    height += kRowGap + bar_height + kBottomPadding;
  }
  layout.host_size = gfx::Size(width, height);
  return layout;
}

void ApplySidebarAlignedTopToolbarLayout(
    views::ProposedLayout& layout,
    const views::View* location_bar,
    const views::View* toggle_button,
    const views::View* back_button,
    const views::View* forward_button,
    const views::View* reload_button,
    int sidebar_edge_x) {
  if (sidebar_edge_x < 0 || !location_bar) {
    return;
  }
  views::ChildLayout* loc = layout.GetLayoutFor(location_bar);
  if (!loc || !loc->visible) {
    return;
  }

  // Keep the sidebar toggle at the left end (right after traffic lights).
  int left_limit = 0;
  if (toggle_button) {
    if (views::ChildLayout* tog = layout.GetLayoutFor(toggle_button);
        tog && tog->visible) {
      left_limit = tog->bounds.right() + 4;
    }
  }

  // Pack Back, Forward (0px tight gap), and Reload (2px gap) together at the
  // right end of the sidebar width.
  views::ChildLayout* back =
      back_button ? layout.GetLayoutFor(back_button) : nullptr;
  views::ChildLayout* fwd =
      forward_button ? layout.GetLayoutFor(forward_button) : nullptr;
  views::ChildLayout* reload =
      reload_button ? layout.GetLayoutFor(reload_button) : nullptr;

  const bool has_back = back && back->visible;
  const bool has_fwd = fwd && fwd->visible;
  const bool has_reload = reload && reload->visible;

  int nav_width = 0;
  if (has_back) {
    nav_width += back->bounds.width();
  }
  if (has_fwd) {
    // Back & Forward sit tightly together (0px gap).
    nav_width += fwd->bounds.width();
  }
  if (has_reload) {
    if (has_back || has_fwd) {
      nav_width += 2;
    }
    nav_width += reload->bounds.width();
  }

  // Anchor the nav group's right edge to the sidebar's right edge (with a 6px
  // breathing gap before the URL bar), without overlapping the sidebar toggle
  // or any other visible sibling (e.g. home, extensions).
  constexpr int kEdgeGap = 6;
  const int loc_right = loc->bounds.right();
  int max_nav_right = loc_right;
  for (const views::ChildLayout& child : layout.child_layouts) {
    if (!child.visible || child.child_view == location_bar ||
        child.child_view == toggle_button || child.child_view == back_button ||
        child.child_view == forward_button ||
        child.child_view == reload_button) {
      continue;
    }
    if (child.bounds.x() >= left_limit && child.bounds.x() < max_nav_right) {
      max_nav_right = child.bounds.x();
    }
  }

  int nav_right = std::max(sidebar_edge_x - kEdgeGap, left_limit + nav_width);
  nav_right = std::min(nav_right, max_nav_right - kEdgeGap);
  if (nav_right < left_limit + nav_width) {
    return;
  }

  // Align the URL / search bar flush with the sidebar's right edge (= webpage
  // left edge) so its width scales live as `total - sidebar_width`.
  const int loc_left = std::max(sidebar_edge_x, nav_right + kEdgeGap);
  if (loc_right - loc_left < 120) {
    return;
  }

  int cursor = nav_right;
  if (has_reload) {
    cursor -= reload->bounds.width();
    reload->bounds.set_x(cursor);
    if (has_back || has_fwd) {
      cursor -= 2;
    }
  }
  if (has_fwd) {
    cursor -= fwd->bounds.width();
    fwd->bounds.set_x(cursor);
  }
  if (has_back) {
    cursor -= back->bounds.width();
    back->bounds.set_x(cursor);
  }

  loc->bounds.set_x(loc_left);
  loc->bounds.set_width(loc_right - loc_left);
}

}  // namespace ripple
