// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPLIT_PANE_DRAG_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPLIT_PANE_DRAG_H_

#include <memory>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_multi_source_observation.h"
#include "base/timer/timer.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "content/public/browser/render_widget_host_view.h"
#include "ui/base/cursor/cursor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_observer.h"

namespace content {
class WebContents;
}  // namespace content

namespace ui {
class EventTarget;
}  // namespace ui

namespace ripple {

// Minimal top-left 6-dot grabber overlay shown in the corner of each
// ContentsContainerView when in Split View, overlaying the page without taking
// vertical space. Clicking activates the pane; dragging initiates floating
// split-pane reordering.
class RippleSplitPaneDragHandle : public views::View {
  METADATA_HEADER(RippleSplitPaneDragHandle, views::View)

 public:
  static constexpr int kSize = 18;
  static constexpr int kHeight = kSize;

  class Delegate {
   public:
    virtual ~Delegate() = default;
    virtual void OnSplitDragHandlePressed() = 0;
    virtual void OnSplitDragStarted(const gfx::Point& screen_point) = 0;
    virtual void OnSplitDragUpdated(const gfx::Point& screen_point) = 0;
    virtual void OnSplitDragEnded(bool commit) = 0;
  };

  explicit RippleSplitPaneDragHandle(Delegate* delegate);
  RippleSplitPaneDragHandle(const RippleSplitPaneDragHandle&) = delete;
  RippleSplitPaneDragHandle& operator=(const RippleSplitPaneDragHandle&) =
      delete;
  ~RippleSplitPaneDragHandle() override;

  void SetActive(bool is_active);

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  ui::Cursor GetCursor(const ui::MouseEvent& event) override;
  void OnPaint(gfx::Canvas* canvas) override;
  void OnMouseEntered(const ui::MouseEvent& event) override;
  void OnMouseExited(const ui::MouseEvent& event) override;
  bool OnMousePressed(const ui::MouseEvent& event) override;
  bool OnMouseDragged(const ui::MouseEvent& event) override;
  void OnMouseReleased(const ui::MouseEvent& event) override;
  void OnMouseCaptureLost() override;
  void VisibilityChanged(views::View* starting_from, bool is_visible) override;
  void RemovedFromWidget() override;

 private:
  class EscapeKeyHandler;

  void UpdateScaleAnimation();
  void InstallEscapeHandler();
  void UninstallEscapeHandler();
  void EndDrag(bool commit);

  const raw_ptr<Delegate> delegate_;
  bool is_active_ = false;
  bool hovered_ = false;
  bool pressed_ = false;
  bool dragging_ = false;
  gfx::Point press_screen_point_;
  std::unique_ptr<EscapeKeyHandler> escape_handler_;
  raw_ptr<ui::EventTarget> pre_target_root_ = nullptr;
};

// Floating scaled-down live card preview of a split pane while it is being
// dragged around in Split View. Uses a non-activating translucent popup Widget
// so it renders cleanly above native WebContents NSViews on macOS.
class RippleSplitPaneDragPreview : public views::WidgetObserver {
 public:
  RippleSplitPaneDragPreview();
  RippleSplitPaneDragPreview(const RippleSplitPaneDragPreview&) = delete;
  RippleSplitPaneDragPreview& operator=(const RippleSplitPaneDragPreview&) =
      delete;
  ~RippleSplitPaneDragPreview() override;

  void Show(views::Widget* parent_widget,
            const gfx::Size& pane_size,
            const gfx::Point& grab_screen_point,
            const gfx::Rect& pane_bounds_in_screen,
            const std::u16string& title,
            const gfx::ImageSkia& favicon,
            content::WebContents* web_contents);
  void MoveTo(const gfx::Point& screen_point);
  void PulseSwapFeedback();
  void CloseWithAnimation();
  void Close();

  bool IsShowing() const { return widget_ != nullptr; }

  // views::WidgetObserver:
  void OnWidgetDestroying(views::Widget* widget) override;

 private:
  class CardView;

  void OnSnapshotAvailable(float device_scale,
                           const content::CopyFromSurfaceResult& result);

  std::unique_ptr<views::Widget> widget_;
  raw_ptr<CardView> card_view_ = nullptr;
  gfx::Size card_size_;
  gfx::Size widget_size_;
  gfx::Vector2d card_inset_;
  gfx::Point grab_offset_;
  base::OneShotTimer close_timer_;
  base::ScopedMultiSourceObservation<views::Widget, views::WidgetObserver>
      widget_observations_{this};

  base::WeakPtrFactory<RippleSplitPaneDragPreview> weak_factory_{this};
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPLIT_PANE_DRAG_H_
