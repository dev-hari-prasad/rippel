// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_FAVORITES_DROP_ZONE_VIEW_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_FAVORITES_DROP_ZONE_VIEW_H_

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/view.h"

class BrowserWindowInterface;

namespace views {
class ImageButton;
class Label;
}  // namespace views

namespace ripple {

// Arc-style "Drag to add Favorites" empty-state card and drag-reveal drop zone
// rendered at the top of the vertical sidebar when there are no Favorites
// (pinned tabs) yet.
//
// - When not dismissed: shows a dashed rounded card with a star-in-circle
//   badge, "Drag to add Favorites", subtitle, and a top-right dismiss (x)
//   button.
// - When dismissed: hidden at rest, but dynamically reveals a compact drop
//   zone at the top of the sidebar whenever the user drags a tab up into the
//   top band, so tabs can still be dragged to Favorites at any time.
class RippleFavoritesDropZoneView : public views::View {
  METADATA_HEADER(RippleFavoritesDropZoneView, views::View)

 public:
  RippleFavoritesDropZoneView(BrowserWindowInterface* browser,
                              base::RepeatingClosure on_layout_changed);
  RippleFavoritesDropZoneView(const RippleFavoritesDropZoneView&) = delete;
  RippleFavoritesDropZoneView& operator=(const RippleFavoritesDropZoneView&) =
      delete;
  ~RippleFavoritesDropZoneView() override;

  void SetCollapsed(bool collapsed);
  void SetHasPinnedTabs(bool has_pinned_tabs);

  // Whether this view should occupy space in TabStripViewLayout.
  bool ShouldShow() const;
  bool is_drag_hovering() const { return is_drag_hovering_; }

  // Called during tab drag from TabStripView::UpdateRippleFolderDragHover.
  // Returns true when `screen_point` is inside the Favorites drop zone.
  bool UpdateDragHover(const gfx::Point& screen_point,
                       const gfx::Rect& strip_screen_bounds);

  // Clears drag state and returns true if the tab was hovering the drop zone
  // (meaning the dropped tab should be pinned to Favorites).
  bool ConsumeDropTarget();

  // Clears any active drag-hover / drag-reveal state (e.g. on drag cancel or
  // widget removal).
  void CancelDrag();

  // views::View:
  void AddedToWidget() override;
  void RemovedFromWidget() override;
  void OnThemeChanged() override;
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void Layout(PassKey) override;
  void OnPaint(gfx::Canvas* canvas) override;

 private:
  void OnDismissPressed();
  void OnDismissedPrefChanged();
  void RefreshAppearance();
  void NotifyLayoutChanged();

  const raw_ptr<BrowserWindowInterface> browser_;
  base::RepeatingClosure on_layout_changed_;
  PrefChangeRegistrar pref_change_registrar_;

  raw_ptr<views::ImageButton> close_button_ = nullptr;
  raw_ptr<views::Label> title_label_ = nullptr;
  raw_ptr<views::Label> subtitle_label_ = nullptr;

  bool collapsed_ = false;
  bool has_pinned_tabs_ = false;
  bool is_dismissed_ = false;
  bool is_drag_hovering_ = false;
  bool drag_revealed_ = false;
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_FAVORITES_DROP_ZONE_VIEW_H_
