// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_favorites_drop_zone_view.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "cc/paint/paint_flags.h"
#include "cc/paint/path_effect.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ripple/sidebar/ripple_spaces_model.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "components/prefs/pref_service.h"
#include "components/vector_icons/vector_icons.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/label.h"

namespace ripple {

namespace {

constexpr int kCardHeight = 112;
constexpr int kCompactDropHeight = 56;
constexpr float kCornerRadius = 12.0f;
constexpr float kCircleRadius = 11.0f;
constexpr int kCloseButtonSize = 20;
constexpr int kCloseIconSize = 12;

SkPath BuildStarPath(float cx, float cy, float outer_r, float inner_r) {
  SkPathBuilder builder;
  for (int i = 0; i < 10; ++i) {
    const float r = (i % 2 == 0) ? outer_r : inner_r;
    const float angle =
        -std::numbers::pi_v<float> / 2.0f +
        static_cast<float>(i) * (std::numbers::pi_v<float> / 5.0f);
    const float x = cx + r * std::cos(angle);
    const float y = cy + r * std::sin(angle);
    if (i == 0) {
      builder.moveTo(x, y);
    } else {
      builder.lineTo(x, y);
    }
  }
  builder.close();
  return builder.detach();
}

}  // namespace

RippleFavoritesDropZoneView::RippleFavoritesDropZoneView(
    BrowserWindowInterface* browser,
    base::RepeatingClosure on_layout_changed)
    : browser_(browser), on_layout_changed_(std::move(on_layout_changed)) {
  GetViewAccessibility().SetName(u"Drag to add Favorites");

  close_button_ = AddChildView(std::make_unique<views::ImageButton>(
      base::BindRepeating(&RippleFavoritesDropZoneView::OnDismissPressed,
                          base::Unretained(this))));
  close_button_->SetTooltipText(u"Dismiss");
  close_button_->GetViewAccessibility().SetName(
      u"Dismiss Favorites suggestion");
  close_button_->SetImageHorizontalAlignment(views::ImageButton::ALIGN_CENTER);
  close_button_->SetImageVerticalAlignment(views::ImageButton::ALIGN_MIDDLE);

  title_label_ = AddChildView(
      std::make_unique<views::Label>(u"Drag to add Favorites"));
  title_label_->SetHorizontalAlignment(gfx::ALIGN_CENTER);
  title_label_->SetAutoColorReadabilityEnabled(false);
  title_label_->SetSubpixelRenderingEnabled(false);
  title_label_->SetFontList(
      gfx::FontList().Derive(0, gfx::Font::NORMAL, gfx::Font::Weight::SEMIBOLD));
  title_label_->SetCanProcessEventsWithinSubtree(false);

  subtitle_label_ = AddChildView(std::make_unique<views::Label>(
      u"Favorites keep your most\nused sites and apps close"));
  subtitle_label_->SetHorizontalAlignment(gfx::ALIGN_CENTER);
  subtitle_label_->SetMultiLine(true);
  subtitle_label_->SetAutoColorReadabilityEnabled(false);
  subtitle_label_->SetSubpixelRenderingEnabled(false);
  subtitle_label_->SetFontList(gfx::FontList().DeriveWithSizeDelta(-1));
  subtitle_label_->SetLineHeight(15);
  subtitle_label_->SetCanProcessEventsWithinSubtree(false);

  if (browser_ && browser_->GetProfile()) {
    PrefService* prefs = browser_->GetProfile()->GetPrefs();
    is_dismissed_ = prefs->GetBoolean(kFavoritesOnboardingDismissedPref);
    pref_change_registrar_.Init(prefs);
    pref_change_registrar_.Add(
        kFavoritesOnboardingDismissedPref,
        base::BindRepeating(&RippleFavoritesDropZoneView::OnDismissedPrefChanged,
                            base::Unretained(this)));
  }

  RefreshAppearance();
}

RippleFavoritesDropZoneView::~RippleFavoritesDropZoneView() = default;

void RippleFavoritesDropZoneView::SetCollapsed(bool collapsed) {
  if (collapsed_ == collapsed) {
    return;
  }
  collapsed_ = collapsed;
  if (collapsed_) {
    is_drag_hovering_ = false;
    drag_revealed_ = false;
  }
  NotifyLayoutChanged();
}

void RippleFavoritesDropZoneView::SetHasPinnedTabs(bool has_pinned_tabs) {
  if (has_pinned_tabs_ == has_pinned_tabs) {
    return;
  }
  has_pinned_tabs_ = has_pinned_tabs;
  if (has_pinned_tabs_) {
    is_drag_hovering_ = false;
    drag_revealed_ = false;
  }
  RefreshAppearance();
  NotifyLayoutChanged();
}

bool RippleFavoritesDropZoneView::ShouldShow() const {
  return !collapsed_ && !has_pinned_tabs_ && (!is_dismissed_ || drag_revealed_);
}

bool RippleFavoritesDropZoneView::UpdateDragHover(
    const gfx::Point& screen_point,
    const gfx::Rect& strip_screen_bounds) {
  if (collapsed_ || has_pinned_tabs_) {
    const bool changed = is_drag_hovering_ || drag_revealed_;
    is_drag_hovering_ = false;
    drag_revealed_ = false;
    if (changed) {
      RefreshAppearance();
      NotifyLayoutChanged();
    }
    return false;
  }

  const bool in_x = screen_point.x() >= strip_screen_bounds.x() - 16 &&
                    screen_point.x() <= strip_screen_bounds.right() + 16;
  bool next_hover = false;
  bool next_revealed = drag_revealed_;

  if (!is_dismissed_) {
    if (in_x && GetVisible()) {
      const gfx::Rect card_screen = GetBoundsInScreen();
      if (!card_screen.IsEmpty() &&
          screen_point.y() >= strip_screen_bounds.y() - 24 &&
          screen_point.y() <= card_screen.bottom() + 6) {
        next_hover = true;
      }
    }
  } else {
    if (!drag_revealed_) {
      // Once dismissed, dragging a tab into the top band of the sidebar
      // dynamically reveals the compact Favorites drop zone.
      if (in_x && screen_point.y() >= strip_screen_bounds.y() - 24 &&
          screen_point.y() <= strip_screen_bounds.y() + 34) {
        next_revealed = true;
        next_hover = true;
      }
    } else {
      const gfx::Rect card_screen = GetBoundsInScreen();
      const int bottom_limit = !card_screen.IsEmpty()
                                   ? card_screen.bottom() + 8
                                   : strip_screen_bounds.y() + kCompactDropHeight;
      if (in_x && screen_point.y() >= strip_screen_bounds.y() - 24 &&
          screen_point.y() <= bottom_limit) {
        next_hover = true;
      } else {
        next_revealed = false;
        next_hover = false;
      }
    }
  }

  const bool revealed_changed = (drag_revealed_ != next_revealed);
  const bool hover_changed = (is_drag_hovering_ != next_hover);
  drag_revealed_ = next_revealed;
  is_drag_hovering_ = next_hover;

  if (revealed_changed || hover_changed) {
    RefreshAppearance();
    if (revealed_changed) {
      NotifyLayoutChanged();
    } else {
      SchedulePaint();
    }
  }

  return is_drag_hovering_;
}

bool RippleFavoritesDropZoneView::ConsumeDropTarget() {
  const bool was_hovering = is_drag_hovering_;
  const bool was_revealed = drag_revealed_;
  is_drag_hovering_ = false;
  drag_revealed_ = false;
  if (was_hovering || was_revealed) {
    RefreshAppearance();
    if (was_revealed) {
      NotifyLayoutChanged();
    } else {
      SchedulePaint();
    }
  }
  return was_hovering;
}

void RippleFavoritesDropZoneView::CancelDrag() {
  if (!is_drag_hovering_ && !drag_revealed_) {
    return;
  }
  is_drag_hovering_ = false;
  drag_revealed_ = false;
  RefreshAppearance();
  NotifyLayoutChanged();
}

void RippleFavoritesDropZoneView::AddedToWidget() {
  views::View::AddedToWidget();
  RefreshAppearance();
}

void RippleFavoritesDropZoneView::RemovedFromWidget() {
  CancelDrag();
  views::View::RemovedFromWidget();
}

void RippleFavoritesDropZoneView::OnThemeChanged() {
  views::View::OnThemeChanged();
  RefreshAppearance();
}

gfx::Size RippleFavoritesDropZoneView::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  const int width =
      available_size.width().is_bounded() ? available_size.width().value() : 0;
  if (!ShouldShow()) {
    return gfx::Size(width, 0);
  }
  return gfx::Size(width, is_dismissed_ ? kCompactDropHeight : kCardHeight);
}

void RippleFavoritesDropZoneView::Layout(PassKey) {
  const int w = width();
  const int h = height();
  if (w <= 0 || h <= 0) {
    return;
  }

  if (close_button_->GetVisible()) {
    close_button_->SetBounds(w - kCloseButtonSize - 6, 6, kCloseButtonSize,
                             kCloseButtonSize);
  }

  if (is_dismissed_) {
    // Compact drag-revealed drop zone: centered prompt below the star badge.
    const int label_w = std::max(0, w - 24);
    title_label_->SetBounds(12, h / 2 + 4, label_w, 18);
    subtitle_label_->SetVisible(false);
  } else {
    const int label_w = std::max(0, w - 20);
    // Star badge is centered at y = 27 (diameter 22: y = 16..38).
    title_label_->SetBounds(10, 45, label_w, 20);
    const int sub_h =
        subtitle_label_->GetHeightForWidth(std::max(40, label_w));
    subtitle_label_->SetBounds(10, 67, label_w, sub_h);
  }
}

void RippleFavoritesDropZoneView::OnPaint(gfx::Canvas* canvas) {
  if (!ShouldShow() || width() <= 0 || height() <= 0) {
    return;
  }

  const ui::ColorProvider* cp = GetColorProvider();
  const SkColor fg = cp ? cp->GetColor(kColorTabForegroundInactiveFrameActive)
                        : SK_ColorWHITE;

  gfx::RectF rect(GetLocalBounds());

  // Subtle recessed fill inside the dashed border.
  cc::PaintFlags fill;
  fill.setAntiAlias(true);
  fill.setStyle(cc::PaintFlags::kFill_Style);
  fill.setColor(SkColorSetA(fg, is_drag_hovering_ ? 0x1A : 0x09));
  canvas->DrawRoundRect(rect, kCornerRadius, fill);

  // Dashed rounded-rect outline.
  cc::PaintFlags stroke;
  stroke.setAntiAlias(true);
  stroke.setStyle(cc::PaintFlags::kStroke_Style);
  stroke.setStrokeWidth(is_drag_hovering_ ? 1.5f : 1.0f);
  stroke.setColor(SkColorSetA(fg, is_drag_hovering_ ? 0x72 : 0x33));
  const float intervals[] = {5.0f, 4.0f};
  stroke.setPathEffect(cc::PathEffect::MakeDash(intervals, 2, 0.0f));
  gfx::RectF stroke_rect = rect;
  stroke_rect.Inset(stroke.getStrokeWidth() * 0.5f);
  canvas->DrawRoundRect(stroke_rect, kCornerRadius - 0.5f, stroke);

  // Star-in-circle badge at the top center.
  const float cx = rect.CenterPoint().x();
  const float cy = is_dismissed_ ? (rect.height() * 0.34f) : 27.0f;

  if (!is_drag_hovering_) {
    cc::PaintFlags ring;
    ring.setAntiAlias(true);
    ring.setStyle(cc::PaintFlags::kStroke_Style);
    ring.setStrokeWidth(1.0f);
    ring.setColor(SkColorSetA(fg, 0x24));
    canvas->DrawCircle(gfx::PointF(cx, cy), kCircleRadius + 3.0f, ring);
  }

  cc::PaintFlags badge_fill;
  badge_fill.setAntiAlias(true);
  badge_fill.setStyle(cc::PaintFlags::kFill_Style);
  badge_fill.setColor(SkColorSetA(fg, is_drag_hovering_ ? 0x4D : 0xEB));
  canvas->DrawCircle(gfx::PointF(cx, cy), kCircleRadius, badge_fill);

  // Cutout / dark star inside the circle.
  const SkColor star_color =
      cp ? cp->GetColor(kColorToolbar) : SkColorSetRGB(0x1E, 0x1E, 0x2E);
  cc::PaintFlags star_flags;
  star_flags.setAntiAlias(true);
  star_flags.setStyle(cc::PaintFlags::kFill_Style);
  star_flags.setColor(SkColorSetA(star_color, is_drag_hovering_ ? 0x99 : 0xFF));
  canvas->DrawPath(BuildStarPath(cx, cy, 6.2f, 2.7f), star_flags);

  views::View::OnPaint(canvas);
}

void RippleFavoritesDropZoneView::OnDismissPressed() {
  if (browser_ && browser_->GetProfile()) {
    browser_->GetProfile()->GetPrefs()->SetBoolean(
        kFavoritesOnboardingDismissedPref, true);
  }
  is_dismissed_ = true;
  is_drag_hovering_ = false;
  drag_revealed_ = false;
  RefreshAppearance();
  NotifyLayoutChanged();
}

void RippleFavoritesDropZoneView::OnDismissedPrefChanged() {
  if (!browser_ || !browser_->GetProfile()) {
    return;
  }
  const bool dismissed = browser_->GetProfile()->GetPrefs()->GetBoolean(
      kFavoritesOnboardingDismissedPref);
  if (is_dismissed_ == dismissed) {
    return;
  }
  is_dismissed_ = dismissed;
  if (!is_dismissed_) {
    drag_revealed_ = false;
  }
  RefreshAppearance();
  NotifyLayoutChanged();
}

void RippleFavoritesDropZoneView::RefreshAppearance() {
  const ui::ColorProvider* cp = GetColorProvider();
  const SkColor fg = cp ? cp->GetColor(kColorTabForegroundInactiveFrameActive)
                        : SK_ColorWHITE;

  const bool show_close = !is_dismissed_;
  close_button_->SetVisible(show_close);
  if (show_close) {
    close_button_->SetImageModel(
        views::Button::STATE_NORMAL,
        ui::ImageModel::FromVectorIcon(
            vector_icons::kCloseIcon,
            SkColorSetA(fg, is_drag_hovering_ ? 0x38 : 0x75), kCloseIconSize));
    close_button_->SetImageModel(
        views::Button::STATE_HOVERED,
        ui::ImageModel::FromVectorIcon(vector_icons::kCloseIcon,
                                       SkColorSetA(fg, 0xDD), kCloseIconSize));
    close_button_->SetImageModel(
        views::Button::STATE_PRESSED,
        ui::ImageModel::FromVectorIcon(vector_icons::kCloseIcon, fg,
                                       kCloseIconSize));
  }

  title_label_->SetText(is_dismissed_ ? u"Drop to add to Favorites"
                                      : u"Drag to add Favorites");
  title_label_->SetEnabledColor(
      SkColorSetA(fg, is_drag_hovering_ ? (is_dismissed_ ? 0xCC : 0x55) : 0xEB));
  subtitle_label_->SetVisible(!is_dismissed_);
  subtitle_label_->SetEnabledColor(
      SkColorSetA(fg, is_drag_hovering_ ? 0x38 : 0x8F));

  SchedulePaint();
}

void RippleFavoritesDropZoneView::NotifyLayoutChanged() {
  InvalidateLayout();
  if (on_layout_changed_) {
    on_layout_changed_.Run();
  }
}

BEGIN_METADATA(RippleFavoritesDropZoneView)
END_METADATA

}  // namespace ripple
