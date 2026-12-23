// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_split_pane_drag.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "base/functional/bind.h"
#include "base/time/time.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_animator.h"
#include "ui/compositor/scoped_layer_animation_settings.h"
#include "ui/events/event.h"
#include "ui/events/event_handler.h"
#include "ui/events/event_target.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/events/types/event_type.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/image/image_skia_operations.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"

namespace ripple {

namespace {

constexpr float kHandleCornerRadius = 5.5f;
constexpr float kDotRadius = 1.1f;
constexpr float kDotColSpacing = 3.5f;
constexpr float kDotRowSpacing = 3.5f;
constexpr float kIdleOpacity = 0.22f;
constexpr int kDragThresholdPx = 4;

gfx::Transform MakeCenteredScaleTransform(const gfx::Size& size, float scale) {
  if (size.IsEmpty() || scale == 1.0f) {
    return gfx::Transform();
  }
  const float cx = size.width() * 0.5f;
  const float cy = size.height() * 0.5f;
  gfx::Transform transform;
  transform.Translate(cx, cy);
  transform.Scale(scale, scale);
  transform.Translate(-cx, -cy);
  return transform;
}

constexpr int kCardHeaderHeight = 26;
constexpr int kCardCornerRadius = 12;
constexpr int kCardMinWidth = 260;
constexpr int kCardMaxWidth = 420;
constexpr int kCardMinHeight = 300;
constexpr int kCardMaxHeight = 540;
constexpr float kCardScale = 0.58f;
constexpr float kMaxCardAnimationScale = 1.18f;

}  // namespace

// =============================================================================
// RippleSplitPaneDragHandle::EscapeKeyHandler
// =============================================================================

class RippleSplitPaneDragHandle::EscapeKeyHandler : public ui::EventHandler {
 public:
  explicit EscapeKeyHandler(RippleSplitPaneDragHandle* owner)
      : owner_(owner) {}
  ~EscapeKeyHandler() override = default;

  void OnKeyEvent(ui::KeyEvent* event) override {
    if (event->type() == ui::EventType::kKeyPressed &&
        event->key_code() == ui::VKEY_ESCAPE) {
      event->SetHandled();
      event->StopPropagation();
      owner_->EndDrag(/*commit=*/false);
    }
  }

 private:
  const raw_ptr<RippleSplitPaneDragHandle> owner_;
};

// =============================================================================
// RippleSplitPaneDragHandle
// =============================================================================

RippleSplitPaneDragHandle::RippleSplitPaneDragHandle(Delegate* delegate)
    : delegate_(delegate) {
  SetVisible(false);
  SetTooltipText(u"Drag to move pane");
  GetViewAccessibility().SetRole(ax::mojom::Role::kButton);
  GetViewAccessibility().SetName(u"Drag to move pane");
  SetPaintToLayer();
  layer()->SetFillsBoundsOpaquely(false);
  layer()->SetOpacity(kIdleOpacity);
}

RippleSplitPaneDragHandle::~RippleSplitPaneDragHandle() {
  UninstallEscapeHandler();
  if (dragging_ && delegate_) {
    dragging_ = false;
    delegate_->OnSplitDragEnded(/*commit=*/false);
  }
}

void RippleSplitPaneDragHandle::SetActive(bool is_active) {
  if (is_active_ != is_active) {
    is_active_ = is_active;
    SchedulePaint();
  }
}

gfx::Size RippleSplitPaneDragHandle::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return gfx::Size(kSize, kSize);
}

ui::Cursor RippleSplitPaneDragHandle::GetCursor(const ui::MouseEvent& event) {
  if (dragging_) {
    return ui::mojom::CursorType::kGrabbing;
  }
  return ui::mojom::CursorType::kGrab;
}

void RippleSplitPaneDragHandle::OnPaint(gfx::Canvas* canvas) {
  if (dragging_) {
    return;
  }
  const auto* colors = GetColorProvider();
  const SkColor bg =
      colors ? colors->GetColor(kColorToolbar) : SkColorSetRGB(30, 30, 34);
  const SkColor fg =
      colors ? colors->GetColor(kColorToolbarText) : SK_ColorWHITE;

  gfx::RectF box(GetLocalBounds());

  // Subtle translucent pill backdrop so the 6-dot grip stays legible over any
  // web page background without consuming vertical layout space.
  cc::PaintFlags bg_flags;
  bg_flags.setAntiAlias(true);
  const uint8_t bg_alpha =
      pressed_ ? 0xE6 : (hovered_ ? 0xCC : (is_active_ ? 0xA8 : 0x88));
  bg_flags.setColor(SkColorSetA(bg, bg_alpha));
  canvas->DrawRoundRect(box, kHandleCornerRadius, bg_flags);

  cc::PaintFlags border_flags;
  border_flags.setAntiAlias(true);
  border_flags.setStyle(cc::PaintFlags::kStroke_Style);
  border_flags.setStrokeWidth(1.0f);
  const uint8_t border_alpha = pressed_ ? 0x55 : (hovered_ ? 0x3A : 0x22);
  border_flags.setColor(SkColorSetA(fg, border_alpha));
  gfx::RectF stroke_box = box;
  stroke_box.Inset(0.5f);
  canvas->DrawRoundRect(stroke_box, kHandleCornerRadius - 0.5f, border_flags);

  // 6-dot (2 columns x 3 rows) drag grip icon.
  cc::PaintFlags dot_flags;
  dot_flags.setAntiAlias(true);
  const uint8_t dot_alpha =
      pressed_ ? 0xFF : (hovered_ ? 0xE6 : (is_active_ ? 0xB8 : 0x80));
  dot_flags.setColor(SkColorSetA(fg, dot_alpha));

  const float start_x = width() * 0.5f - kDotColSpacing * 0.5f;
  const float start_y = height() * 0.5f - kDotRowSpacing;
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 2; ++col) {
      canvas->DrawCircle(
          gfx::PointF(start_x + col * kDotColSpacing,
                      start_y + row * kDotRowSpacing),
          kDotRadius, dot_flags);
    }
  }
}

void RippleSplitPaneDragHandle::UpdateScaleAnimation() {
  if (!layer()) {
    return;
  }
  ui::ScopedLayerAnimationSettings settings(layer()->GetAnimator());
  settings.SetTransitionDuration(base::Milliseconds(110));
  settings.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
  settings.SetPreemptionStrategy(
      ui::LayerAnimator::IMMEDIATELY_ANIMATE_TO_NEW_TARGET);
  const float scale = pressed_ ? 0.90f : (hovered_ ? 1.06f : 1.0f);
  const float opacity =
      (pressed_ || hovered_ || dragging_) ? 1.0f : kIdleOpacity;
  layer()->SetTransform(MakeCenteredScaleTransform(size(), scale));
  layer()->SetOpacity(opacity);
}

void RippleSplitPaneDragHandle::OnMouseEntered(const ui::MouseEvent& event) {
  if (!hovered_) {
    hovered_ = true;
    UpdateScaleAnimation();
    SchedulePaint();
  }
}

void RippleSplitPaneDragHandle::OnMouseExited(const ui::MouseEvent& event) {
  if (hovered_) {
    hovered_ = false;
    UpdateScaleAnimation();
    SchedulePaint();
  }
}

bool RippleSplitPaneDragHandle::OnMousePressed(const ui::MouseEvent& event) {
  if (!event.IsOnlyLeftMouseButton()) {
    return false;
  }
  press_screen_point_ = event.location();
  views::View::ConvertPointToScreen(this, &press_screen_point_);
  pressed_ = true;
  dragging_ = false;
  UpdateScaleAnimation();
  SchedulePaint();
  if (delegate_) {
    delegate_->OnSplitDragHandlePressed();
  }
  return true;
}

bool RippleSplitPaneDragHandle::OnMouseDragged(const ui::MouseEvent& event) {
  if (!pressed_) {
    return false;
  }
  gfx::Point screen_pt = event.location();
  views::View::ConvertPointToScreen(this, &screen_pt);

  if (!dragging_) {
    const gfx::Vector2d delta = screen_pt - press_screen_point_;
    if (std::abs(delta.x()) < kDragThresholdPx &&
        std::abs(delta.y()) < kDragThresholdPx) {
      return true;
    }
    dragging_ = true;
    InstallEscapeHandler();
    SchedulePaint();
    if (delegate_) {
      delegate_->OnSplitDragStarted(press_screen_point_);
    }
  }

  if (dragging_ && delegate_) {
    delegate_->OnSplitDragUpdated(screen_pt);
  }
  return true;
}

void RippleSplitPaneDragHandle::OnMouseReleased(const ui::MouseEvent& event) {
  EndDrag(/*commit=*/true);
}

void RippleSplitPaneDragHandle::OnMouseCaptureLost() {
  EndDrag(/*commit=*/false);
}

void RippleSplitPaneDragHandle::VisibilityChanged(views::View* starting_from,
                                                  bool is_visible) {
  views::View::VisibilityChanged(starting_from, is_visible);
  if (!is_visible && (pressed_ || dragging_)) {
    EndDrag(/*commit=*/false);
  }
}

void RippleSplitPaneDragHandle::RemovedFromWidget() {
  if (pressed_ || dragging_) {
    EndDrag(/*commit=*/false);
  } else {
    UninstallEscapeHandler();
  }
  views::View::RemovedFromWidget();
}

void RippleSplitPaneDragHandle::InstallEscapeHandler() {
  if (escape_handler_) {
    return;
  }
  views::Widget* widget = GetWidget();
  if (!widget || !widget->GetRootView()) {
    return;
  }
  escape_handler_ = std::make_unique<EscapeKeyHandler>(this);
  pre_target_root_ = widget->GetRootView();
  pre_target_root_->AddPreTargetHandler(escape_handler_.get(),
                                        ui::EventTarget::Priority::kSystem);
}

void RippleSplitPaneDragHandle::UninstallEscapeHandler() {
  if (pre_target_root_ && escape_handler_) {
    pre_target_root_->RemovePreTargetHandler(escape_handler_.get());
  }
  pre_target_root_ = nullptr;
  escape_handler_.reset();
}

void RippleSplitPaneDragHandle::EndDrag(bool commit) {
  const bool was_dragging = dragging_;
  pressed_ = false;
  dragging_ = false;
  UninstallEscapeHandler();
  UpdateScaleAnimation();
  SchedulePaint();
  if (!commit) {
    if (views::Widget* widget = GetWidget()) {
      widget->ReleaseCapture();
    }
  }
  if (was_dragging && delegate_) {
    delegate_->OnSplitDragEnded(commit);
  }
}

BEGIN_METADATA(RippleSplitPaneDragHandle)
END_METADATA

// =============================================================================
// RippleSplitPaneDragPreview::CardView
// =============================================================================

class RippleSplitPaneDragPreview::CardView : public views::View {
  METADATA_HEADER(CardView, views::View)

 public:
  CardView(const std::u16string& title, const gfx::ImageSkia& favicon) {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);

    favicon_view_ = AddChildView(std::make_unique<views::ImageView>());
    if (!favicon.isNull()) {
      favicon_view_->SetImage(ui::ImageModel::FromImageSkia(
          gfx::ImageSkiaOperations::CreateResizedImage(
              favicon, skia::ImageOperations::RESIZE_BEST, gfx::Size(14, 14))));
    } else {
      favicon_view_->SetImage(ui::ImageModel::FromVectorIcon(
          vector_icons::kGlobeIcon, ui::kColorMenuIcon, 14));
    }

    title_label_ = AddChildView(std::make_unique<views::Label>(title));
    title_label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    title_label_->SetElideBehavior(gfx::ELIDE_TAIL);
    title_label_->SetSubpixelRenderingEnabled(false);
    title_label_->SetAutoColorReadabilityEnabled(false);
    title_label_->SetFontList(
        title_label_->font_list().DeriveWithSizeDelta(-1));

    close_icon_ = AddChildView(std::make_unique<views::ImageView>());
    close_icon_->SetImage(ui::ImageModel::FromVectorIcon(
        vector_icons::kCloseIcon, ui::kColorMenuIcon, 12));
  }

  void SetSnapshot(const gfx::ImageSkia& snapshot) {
    snapshot_ = snapshot;
    SchedulePaint();
  }

  void Layout(PassKey) override {
    const int w = width();
    const int pad = 10;
    favicon_view_->SetBounds(pad, (kCardHeaderHeight - 14) / 2, 14, 14);
    close_icon_->SetBounds(w - pad - 12, (kCardHeaderHeight - 12) / 2, 12, 12);
    const int label_x = pad + 14 + 6;
    const int label_w = std::max(0, (w - pad - 12 - 6) - label_x);
    title_label_->SetBounds(label_x, 0, label_w, kCardHeaderHeight);
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    if (const auto* colors = GetColorProvider()) {
      title_label_->SetEnabledColor(
          SkColorSetA(colors->GetColor(kColorToolbarText), 0xDC));
    }
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const auto* colors = GetColorProvider();
    const SkColor toolbar_bg =
        colors ? colors->GetColor(kColorToolbar) : SkColorSetRGB(32, 32, 36);
    const SkColor fg =
        colors ? colors->GetColor(kColorToolbarText) : SK_ColorWHITE;

    const gfx::Rect bounds = GetLocalBounds();
    SkRRect rrect = SkRRect::MakeRectXY(gfx::RectToSkRect(bounds),
                                        kCardCornerRadius, kCardCornerRadius);

    canvas->Save();
    canvas->ClipPath(SkPath::RRect(rrect), true);

    // Card background
    canvas->FillRect(bounds, toolbar_bg);

    // Body area below mini header
    const gfx::Rect body_rect(0, kCardHeaderHeight, width(),
                              std::max(0, height() - kCardHeaderHeight));
    if (!snapshot_.isNull() && !body_rect.IsEmpty()) {
      // Scale snapshot to cover the body rect width while preserving aspect.
      const float sx =
          static_cast<float>(body_rect.width()) / snapshot_.width();
      const int scaled_h = std::max(1, static_cast<int>(snapshot_.height() * sx));
      canvas->DrawImageInt(snapshot_, 0, 0, snapshot_.width(),
                           snapshot_.height(), body_rect.x(), body_rect.y(),
                           body_rect.width(), scaled_h, true);
    } else if (!body_rect.IsEmpty()) {
      canvas->FillRect(body_rect, SkColorSetA(fg, 0x0A));
    }

    // Subtle 1px separator under header
    cc::PaintFlags sep;
    sep.setColor(SkColorSetA(fg, 0x1A));
    sep.setStrokeWidth(1.0f);
    canvas->DrawLine(gfx::PointF(0.0f, kCardHeaderHeight - 0.5f),
                     gfx::PointF(static_cast<float>(width()),
                                 kCardHeaderHeight - 0.5f),
                     sep);

    canvas->Restore();

    // Crisp outer border
    cc::PaintFlags border;
    border.setAntiAlias(true);
    border.setStyle(cc::PaintFlags::kStroke_Style);
    border.setStrokeWidth(1.0f);
    border.setColor(SkColorSetA(fg, 0x33));
    gfx::RectF stroke_rect(bounds);
    stroke_rect.Inset(0.5f);
    canvas->DrawRoundRect(stroke_rect, kCardCornerRadius, border);
  }

 private:
  raw_ptr<views::ImageView> favicon_view_ = nullptr;
  raw_ptr<views::Label> title_label_ = nullptr;
  raw_ptr<views::ImageView> close_icon_ = nullptr;
  gfx::ImageSkia snapshot_;
};

BEGIN_METADATA(RippleSplitPaneDragPreview, CardView)
END_METADATA

// =============================================================================
// RippleSplitPaneDragPreview
// =============================================================================

RippleSplitPaneDragPreview::RippleSplitPaneDragPreview() = default;

RippleSplitPaneDragPreview::~RippleSplitPaneDragPreview() {
  Close();
}

void RippleSplitPaneDragPreview::Show(views::Widget* parent_widget,
                                      const gfx::Size& pane_size,
                                      const gfx::Point& grab_screen_point,
                                      const gfx::Rect& pane_bounds_in_screen,
                                      const std::u16string& title,
                                      const gfx::ImageSkia& favicon,
                                      content::WebContents* web_contents) {
  Close();
  if (!parent_widget) {
    return;
  }

  const int w = std::clamp(static_cast<int>(pane_size.width() * kCardScale),
                           kCardMinWidth, kCardMaxWidth);
  const int h = std::clamp(static_cast<int>(pane_size.height() * kCardScale),
                           kCardMinHeight, kCardMaxHeight);
  card_size_ = gfx::Size(w, h);

  // Pad the translucent popup widget so the card layer can scale up to
  // kMaxCardAnimationScale (1.18x) during lift/close animations without clipping
  // its corners or border.
  const float overflow = (kMaxCardAnimationScale - 1.0f) * 0.5f;
  const int pad_x = static_cast<int>(std::ceil(w * overflow));
  const int pad_y = static_cast<int>(std::ceil(h * overflow));
  card_inset_ = gfx::Vector2d(pad_x, pad_y);
  widget_size_ = gfx::Size(w + 2 * pad_x, h + 2 * pad_y);

  // Anchor cursor horizontally proportional to where the user grabbed the pane,
  // and vertically on the card's mini header.
  float rel_x = 0.5f;
  if (pane_bounds_in_screen.width() > 0) {
    rel_x = std::clamp(
        static_cast<float>(grab_screen_point.x() - pane_bounds_in_screen.x()) /
            pane_bounds_in_screen.width(),
        0.15f, 0.85f);
  }
  grab_offset_ = gfx::Point(static_cast<int>(w * rel_x), kCardHeaderHeight / 2);

  widget_ = std::make_unique<views::Widget>();
  views::Widget::InitParams params(
      views::Widget::InitParams::CLIENT_OWNS_WIDGET,
      views::Widget::InitParams::TYPE_POPUP);
  params.z_order = ui::ZOrderLevel::kFloatingUIElement;
  params.opacity = views::Widget::InitParams::WindowOpacity::kTranslucent;
  params.accept_events = false;
  params.activatable = views::Widget::InitParams::Activatable::kNo;
  params.shadow_type = views::Widget::InitParams::ShadowType::kNone;
  params.parent = parent_widget->GetNativeView();
  params.bounds = gfx::Rect(
      grab_screen_point.x() - grab_offset_.x() - card_inset_.x(),
      grab_screen_point.y() - grab_offset_.y() - card_inset_.y(),
      widget_size_.width(), widget_size_.height());
  widget_->Init(std::move(params));

  widget_observations_.AddObservation(parent_widget);
  widget_observations_.AddObservation(widget_.get());

  auto container = std::make_unique<views::View>();
  card_view_ = container->AddChildView(
      std::make_unique<CardView>(title, favicon));
  widget_->SetContentsView(std::move(container));
  card_view_->SetBounds(card_inset_.x(), card_inset_.y(), w, h);
  widget_->Show();

  // Scale-down lift-off animation from larger size into the floating card.
  if (ui::Layer* layer = card_view_->layer()) {
    layer->SetOpacity(0.75f);
    layer->SetTransform(MakeCenteredScaleTransform(card_size_, 1.18f));
    ui::ScopedLayerAnimationSettings settings(layer->GetAnimator());
    settings.SetTransitionDuration(base::Milliseconds(180));
    settings.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
    settings.SetPreemptionStrategy(
        ui::LayerAnimator::IMMEDIATELY_ANIMATE_TO_NEW_TARGET);
    layer->SetOpacity(1.0f);
    layer->SetTransform(gfx::Transform());
  }

  if (web_contents) {
    if (content::RenderWidgetHostView* rwhv =
            web_contents->GetRenderWidgetHostView()) {
      const float scale = rwhv->GetDeviceScaleFactor();
      rwhv->CopyFromSurfaceSecure(
          gfx::Rect(), gfx::Size(), base::TimeDelta(),
          base::BindOnce(&RippleSplitPaneDragPreview::OnSnapshotAvailable,
                         weak_factory_.GetWeakPtr(), scale));
    }
  }
}

void RippleSplitPaneDragPreview::MoveTo(const gfx::Point& screen_point) {
  if (!widget_) {
    return;
  }
  widget_->SetBounds(
      gfx::Rect(screen_point.x() - grab_offset_.x() - card_inset_.x(),
                screen_point.y() - grab_offset_.y() - card_inset_.y(),
                widget_size_.width(), widget_size_.height()));
}

void RippleSplitPaneDragPreview::PulseSwapFeedback() {
  if (!card_view_ || !card_view_->layer()) {
    return;
  }
  ui::Layer* layer = card_view_->layer();
  layer->SetTransform(MakeCenteredScaleTransform(card_size_, 1.05f));
  ui::ScopedLayerAnimationSettings settings(layer->GetAnimator());
  settings.SetTransitionDuration(base::Milliseconds(140));
  settings.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
  settings.SetPreemptionStrategy(
      ui::LayerAnimator::IMMEDIATELY_ANIMATE_TO_NEW_TARGET);
  layer->SetTransform(gfx::Transform());
}

void RippleSplitPaneDragPreview::CloseWithAnimation() {
  if (!widget_ || !card_view_ || !card_view_->layer()) {
    Close();
    return;
  }
  ui::Layer* layer = card_view_->layer();
  ui::ScopedLayerAnimationSettings settings(layer->GetAnimator());
  settings.SetTransitionDuration(base::Milliseconds(140));
  settings.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
  settings.SetPreemptionStrategy(
      ui::LayerAnimator::IMMEDIATELY_ANIMATE_TO_NEW_TARGET);
  layer->SetOpacity(0.0f);
  layer->SetTransform(MakeCenteredScaleTransform(card_size_, 1.12f));

  close_timer_.Start(FROM_HERE, base::Milliseconds(150),
                     base::BindOnce(&RippleSplitPaneDragPreview::Close,
                                    weak_factory_.GetWeakPtr()));
}

void RippleSplitPaneDragPreview::Close() {
  close_timer_.Stop();
  weak_factory_.InvalidateWeakPtrs();
  widget_observations_.RemoveAllObservations();
  card_view_ = nullptr;
  if (widget_) {
    widget_->CloseNow();
    widget_.reset();
  }
}

void RippleSplitPaneDragPreview::OnWidgetDestroying(views::Widget* widget) {
  Close();
}

void RippleSplitPaneDragPreview::OnSnapshotAvailable(
    float device_scale,
    const content::CopyFromSurfaceResult& result) {
  if (!widget_ || !card_view_ || !result.has_value() ||
      result->bitmap.drawsNothing()) {
    return;
  }
  gfx::ImageSkia snapshot =
      gfx::ImageSkia::CreateFromBitmap(result->bitmap, device_scale);
  card_view_->SetSnapshot(snapshot);
}

}  // namespace ripple
