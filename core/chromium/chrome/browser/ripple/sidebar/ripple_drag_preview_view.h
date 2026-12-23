// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_DRAG_PREVIEW_VIEW_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_DRAG_PREVIEW_VIEW_H_

#include <string>

#include "base/memory/raw_ptr.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/views/view.h"

namespace views {
class ImageView;
class Label;
}  // namespace views

namespace ripple {

// Floating translucent Zen-style drag pill rendered on top of the sidebar
// while dragging a tab over Folders, Space header, or Favorites. When entering
// the Favorites drop zone, it smoothly morphs into a compact square Favorite
// icon tile (and morphs back to a tab pill when dragged out).
class RippleDragPreviewView : public views::View,
                              public gfx::AnimationDelegate {
  METADATA_HEADER(RippleDragPreviewView, views::View)

 public:
  RippleDragPreviewView();
  RippleDragPreviewView(const RippleDragPreviewView&) = delete;
  RippleDragPreviewView& operator=(const RippleDragPreviewView&) = delete;
  ~RippleDragPreviewView() override;

  void ShowAt(const gfx::Point& local_center,
              int row_width,
              const std::u16string& title,
              const gfx::ImageSkia& favicon);
  void SetFavoriteTileMode(bool is_tile);
  void HidePreview();

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override;
  void OnThemeChanged() override;

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override;

 private:
  void UpdateBoundsAndLayout();
  void UpdateThemeColors();
  double GetTileProgress() const;

  raw_ptr<views::ImageView> icon_ = nullptr;
  raw_ptr<views::Label> label_ = nullptr;

  gfx::Point local_center_;
  int row_width_ = 160;
  bool is_tile_mode_ = false;
  bool using_fallback_icon_ = false;
  gfx::SlideAnimation tile_animation_{this};
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_DRAG_PREVIEW_VIEW_H_
