// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_drag_preview_view.h"

#include <algorithm>
#include <cmath>

#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/widget/widget.h"

namespace ripple {

namespace {
constexpr int kPillIconSize = 16;
constexpr int kTileIconSize = 22;
constexpr int kIconLabelGap = 8;
constexpr int kPillPadX = 8;
constexpr float kPillCornerRadius = 8.0f;
constexpr float kTileCornerRadius = 12.0f;
}  // namespace

RippleDragPreviewView::RippleDragPreviewView() {
  SetCanProcessEventsWithinSubtree(false);
  GetViewAccessibility().SetIsIgnored(true);
  SetPaintToLayer();
  layer()->SetFillsBoundsOpaquely(false);
  SetVisible(false);

  tile_animation_.SetSlideDuration(base::Milliseconds(160));
  tile_animation_.SetTweenType(gfx::Tween::EASE_OUT);

  icon_ = AddChildView(std::make_unique<views::ImageView>());
  icon_->SetImageSize(gfx::Size(kPillIconSize, kPillIconSize));

  label_ = AddChildView(std::make_unique<views::Label>());
  label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  label_->SetElideBehavior(gfx::ELIDE_TAIL);
  label_->SetAutoColorReadabilityEnabled(false);
  label_->SetSubpixelRenderingEnabled(false);
  label_->SetFontList(
      gfx::FontList().DeriveWithWeight(gfx::Font::Weight::MEDIUM));
}

RippleDragPreviewView::~RippleDragPreviewView() = default;

void RippleDragPreviewView::ShowAt(const gfx::Point& local_center,
                                   int row_width,
                                   const std::u16string& title,
                                   const gfx::ImageSkia& favicon) {
  local_center_ = local_center;
  row_width_ = std::max(80, row_width);

  label_->SetText(title.empty() ? u"Tab" : title);
  using_fallback_icon_ = favicon.isNull();
  if (!using_fallback_icon_) {
    icon_->SetImage(ui::ImageModel::FromImageSkia(favicon));
  }

  SetVisible(true);
  UpdateBoundsAndLayout();
  UpdateThemeColors();
  SchedulePaint();
}

void RippleDragPreviewView::SetFavoriteTileMode(bool is_tile) {
  if (is_tile_mode_ == is_tile) {
    return;
  }
  is_tile_mode_ = is_tile;
  if (is_tile_mode_) {
    tile_animation_.Show();
  } else {
    tile_animation_.Hide();
  }
}

void RippleDragPreviewView::HidePreview() {
  if (GetVisible()) {
    SetVisible(false);
  }
  is_tile_mode_ = false;
  tile_animation_.Reset(0.0);
}

double RippleDragPreviewView::GetTileProgress() const {
  return std::clamp(tile_animation_.GetCurrentValue(), 0.0, 1.0);
}

void RippleDragPreviewView::UpdateBoundsAndLayout() {
  const double t = GetTileProgress();
  const int row_height = GetLayoutConstant(LayoutConstant::kVerticalTabHeight);
  const int pad_x =
      GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding);

  const int pill_x = pad_x;
  const int pill_y = std::max(0, local_center_.y() - row_height / 2);
  const int pill_w = row_width_;
  const int pill_h = row_height;

  const int tile_size =
      GetLayoutConstant(LayoutConstant::kVerticalTabPinnedHeight);
  const int tile_x = std::max(0, local_center_.x() - tile_size / 2);
  const int tile_y = std::max(0, local_center_.y() - tile_size / 2);

  const int x = gfx::Tween::IntValueBetween(t, pill_x, tile_x);
  const int y = gfx::Tween::IntValueBetween(t, pill_y, tile_y);
  const int w = gfx::Tween::IntValueBetween(t, pill_w, tile_size);
  const int h = gfx::Tween::IntValueBetween(t, pill_h, tile_size);

  SetBounds(x, y, w, h);

  const int icon_sz = gfx::Tween::IntValueBetween(t, kPillIconSize, kTileIconSize);
  icon_->SetImageSize(gfx::Size(icon_sz, icon_sz));

  const int pill_icon_x = kPillPadX;
  const int tile_icon_x = (w - icon_sz) / 2;
  const int icon_x = gfx::Tween::IntValueBetween(t, pill_icon_x, tile_icon_x);
  const int icon_y = (h - icon_sz) / 2;
  icon_->SetBounds(icon_x, icon_y, icon_sz, icon_sz);

  if (t >= 0.45) {
    label_->SetVisible(false);
  } else {
    label_->SetVisible(true);
    const uint8_t alpha =
        static_cast<uint8_t>(std::round((1.0 - t / 0.45) * 255.0));
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      const bool is_active = !GetWidget() || GetWidget()->IsActive();
      const SkColor fg = cp->GetColor(is_active
                                          ? kColorTabForegroundActiveFrameActive
                                          : kColorTabForegroundActiveFrameInactive);
      label_->SetEnabledColor(SkColorSetA(fg, alpha));
    }
    const int label_x = icon_x + icon_sz + kIconLabelGap;
    const int label_w = std::max(0, w - label_x - kPillPadX);
    label_->SetBounds(label_x, 0, label_w, h);
  }
}

void RippleDragPreviewView::AnimationProgressed(
    const gfx::Animation* animation) {
  if (animation == &tile_animation_ && GetVisible()) {
    UpdateBoundsAndLayout();
    SchedulePaint();
  }
}

void RippleDragPreviewView::OnThemeChanged() {
  views::View::OnThemeChanged();
  UpdateThemeColors();
  SchedulePaint();
}

void RippleDragPreviewView::UpdateThemeColors() {
  const ui::ColorProvider* cp = GetColorProvider();
  if (!cp) {
    return;
  }
  const bool is_active = !GetWidget() || GetWidget()->IsActive();
  const SkColor fg = cp->GetColor(is_active
                                      ? kColorTabForegroundActiveFrameActive
                                      : kColorTabForegroundActiveFrameInactive);
  if (using_fallback_icon_) {
    icon_->SetImage(ui::ImageModel::FromVectorIcon(
        kGlobeIcon, SkColorSetA(fg, 0xCC), kPillIconSize));
  }
  if (label_->GetVisible()) {
    const double t = GetTileProgress();
    const uint8_t alpha =
        t >= 0.45 ? 0
                  : static_cast<uint8_t>(std::round((1.0 - t / 0.45) * 255.0));
    label_->SetEnabledColor(SkColorSetA(fg, alpha));
  }
}

void RippleDragPreviewView::OnPaint(gfx::Canvas* canvas) {
  const ui::ColorProvider* cp = GetColorProvider();
  if (!cp) {
    views::View::OnPaint(canvas);
    return;
  }

  const bool is_active = !GetWidget() || GetWidget()->IsActive();
  const double t = GetTileProgress();
  const float corner_radius =
      static_cast<float>(gfx::Tween::DoubleValueBetween(t, kPillCornerRadius,
                                                        kTileCornerRadius));

  const SkColor tab_bg = cp->GetColor(is_active
                                          ? kColorTabBackgroundActiveFrameActive
                                          : kColorTabBackgroundActiveFrameInactive);
  const SkColor accent = cp->GetColor(ui::kColorSysPrimary);
  const SkColor fg = cp->GetColor(is_active
                                      ? kColorTabForegroundActiveFrameActive
                                      : kColorTabForegroundActiveFrameInactive);

  const SkColor pill_fill =
      SkColorSetA(color_utils::AlphaBlend(accent, tab_bg, 0.25f), 0xE0);
  const SkColor tile_fill = SkColorSetA(tab_bg, 0xC8);
  const SkColor fill_color =
      gfx::Tween::ColorValueBetween(t, pill_fill, tile_fill);

  cc::PaintFlags fill;
  fill.setAntiAlias(true);
  fill.setStyle(cc::PaintFlags::kFill_Style);
  fill.setColor(fill_color);
  canvas->DrawRoundRect(gfx::RectF(GetLocalBounds()), corner_radius, fill);

  const SkColor pill_stroke = SkColorSetA(accent, 0xB0);
  const SkColor tile_stroke = SkColorSetA(fg, 0x3D);
  const SkColor stroke_color =
      gfx::Tween::ColorValueBetween(t, pill_stroke, tile_stroke);

  cc::PaintFlags stroke;
  stroke.setAntiAlias(true);
  stroke.setStyle(cc::PaintFlags::kStroke_Style);
  stroke.setStrokeWidth(1.0f);
  stroke.setColor(stroke_color);
  gfx::RectF stroke_rect(GetLocalBounds());
  stroke_rect.Inset(0.5f);
  canvas->DrawRoundRect(stroke_rect, corner_radius - 0.5f, stroke);

  views::View::OnPaint(canvas);
}

BEGIN_METADATA(RippleDragPreviewView)
END_METADATA

}  // namespace ripple
