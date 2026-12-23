// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACE_HEADER_VIEW_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACE_HEADER_VIEW_H_

#include <memory>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "chrome/browser/ripple/sidebar/ripple_space_controller.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/view.h"

class BrowserWindowInterface;

namespace views {
class ImageView;
class Label;
class LabelButton;
}  // namespace views

namespace ripple {

// The active Space's title between the favorites grid and the tab list, as in
// Arc ("Personal", "Gaming"), with Arc's "Clear" on the same row.
//
//   [icon] Space name ..................... [x Clear]
//
// Hidden while the sidebar is collapsed.
class RippleSpaceHeaderView : public views::View,
                              public RippleSpaceController::Observer {
  METADATA_HEADER(RippleSpaceHeaderView, views::View)

 public:
  // |on_active_space_changed| lets the tab strip re-run its layout so it
  // shows the new Space's tabs.
  RippleSpaceHeaderView(BrowserWindowInterface* browser,
                        base::RepeatingClosure on_active_space_changed);
  RippleSpaceHeaderView(const RippleSpaceHeaderView&) = delete;
  RippleSpaceHeaderView& operator=(const RippleSpaceHeaderView&) = delete;
  ~RippleSpaceHeaderView() override;

  // Whether the header takes part in the tab strip layout.
  static bool ShouldShow(BrowserWindowInterface* browser);

  // Returns true when Clear or Undo action is available even without pins.
  bool HasActionAvailable() const;

  // Called by TabStripView when the pointer enters or exits the sidebar so the
  // Arc-style "↓ Clear" button fades in on sidebar hover and hides otherwise.
  void SetSidebarHovered(bool hovered);

  // When collapsed, paints only a compact horizontal hairline separator.
  void SetCollapsed(bool collapsed);

  // RippleSpaceController::Observer:
  void OnSpacesChanged() override;
  void OnActiveSpaceChanged() override;
  void OnSpaceTabsChanged() override;

  // views::View:
  void AddedToWidget() override;
  void OnThemeChanged() override;
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void OnPaint(gfx::Canvas* canvas) override;
  bool OnMousePressed(const ui::MouseEvent& event) override;
  void OnMouseEntered(const ui::MouseEvent& event) override;
  void OnMouseExited(const ui::MouseEvent& event) override;

 private:
  void Attach();
  bool IsHomeSpace() const;
  void Update();
  void UpdateSpaceIcon();
  void OnClearOrUndoPressed();
  void ExpireUndo();
  void UpdateClearButtonState();

  const raw_ptr<BrowserWindowInterface> browser_;
  base::RepeatingClosure on_active_space_changed_;
  base::WeakPtr<RippleSpaceController> controller_;

  raw_ptr<views::ImageView> icon_ = nullptr;
  raw_ptr<views::Label> title_ = nullptr;
  raw_ptr<views::LabelButton> clear_button_ = nullptr;

  bool hovered_ = false;
  bool sidebar_hovered_ = false;
  bool collapsed_ = false;
  int last_cleared_count_ = 0;
  base::OneShotTimer undo_timer_;
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACE_HEADER_VIEW_H_
