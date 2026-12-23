// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_create_space_view.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/ripple/sidebar/ripple_space_icons.h"
#include "chrome/browser/ripple/sidebar/ripple_theme_picker_view.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/base/base_window.h"
#include "ui/base/cursor/cursor.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/widget/widget.h"

namespace ripple {
namespace {

constexpr int kRowRadius = 10;
constexpr int kRowHeight = 36;
constexpr int kIconGridColumns = 6;
constexpr int kIconCellSize = 30;

SkColor CardFillColor(const ui::ColorProvider* cp, bool hovered) {
  const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
  return SkColorSetA(fg, hovered ? 0x1A : 0x0F);
}

// Arc-style 3-card fan hero illustration above "Create a Space".
class SpaceCardsHero : public views::View {
  METADATA_HEADER(SpaceCardsHero, views::View)

 public:
  SpaceCardsHero() { SetPreferredSize(gfx::Size(64, 42)); }

  void SetAccent(std::optional<SkColor> color) {
    accent_ = color;
    SchedulePaint();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const SkColor border = SkColorSetA(
        cp->GetColor(kColorTabForegroundActiveFrameActive), 0x2E);

    auto draw_card = [&](float cx, float cy, float angle_deg, SkColor fill) {
      gfx::ScopedCanvas scoped(canvas);
      canvas->Translate(gfx::Vector2d(cx, cy));
      canvas->sk_canvas()->rotate(angle_deg);
      const gfx::RectF r(-11.f, -13.f, 22.f, 26.f);
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setColor(fill);
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(
              SkRRect::MakeRectXY(gfx::RectFToSkRect(r), 4.f, 4.f)),
          flags);
      flags.setStyle(cc::PaintFlags::kStroke_Style);
      flags.setStrokeWidth(1.f);
      flags.setColor(border);
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(
              SkRRect::MakeRectXY(gfx::RectFToSkRect(r), 4.f, 4.f)),
          flags);
    };

    const float cx = width() / 2.f;
    const float cy = height() / 2.f + 2.f;
    draw_card(cx - 11.f, cy + 1.f, -12.f,
              accent_.value_or(cp->GetColor(ui::kColorSysPrimary)));
    draw_card(cx + 11.f, cy + 1.f, 12.f, cp->GetColor(ui::kColorSysTertiary));
    draw_card(cx, cy - 2.f, 0.f,
              cp->GetColor(ui::kColorSysSurfaceContainerHighest));
  }

 private:
  std::optional<SkColor> accent_;
};

BEGIN_METADATA(SpaceCardsHero)
END_METADATA

// Dashed squircle icon picker button inside the name row.
class SpaceIconPickerButton : public views::Button {
  METADATA_HEADER(SpaceIconPickerButton, views::Button)

 public:
  explicit SpaceIconPickerButton(PressedCallback callback)
      : views::Button(std::move(callback)) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(24, 24));
    SetTooltipText(u"Choose icon");
    GetViewAccessibility().SetName(u"Choose Space icon");
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), 7);
  }

  void SetIcon(const std::string& icon, bool chosen) {
    icon_ = icon;
    chosen_ = chosen;
    SchedulePaint();
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const SkColor fg = cp->GetColor(ui::kColorIcon);
    gfx::RectF r(GetLocalBounds());
    r.Inset(0.75f);

    if (!chosen_) {
      // Dashed squircle border around "+" just like Arc.
      cc::PaintFlags stroke;
      stroke.setAntiAlias(true);
      stroke.setStyle(cc::PaintFlags::kStroke_Style);
      stroke.setStrokeWidth(1.f);
      stroke.setColor(SkColorSetA(fg, 0x55));
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(
              SkRRect::MakeRectXY(gfx::RectFToSkRect(r), 6.f, 6.f)),
          stroke);

      const gfx::PointF c = r.CenterPoint();
      cc::PaintFlags plus;
      plus.setAntiAlias(true);
      plus.setStrokeWidth(1.4f);
      plus.setStrokeCap(cc::PaintFlags::kRound_Cap);
      plus.setColor(SkColorSetA(fg, 0xB0));
      canvas->DrawLine(gfx::PointF(c.x() - 4.f, c.y()),
                       gfx::PointF(c.x() + 4.f, c.y()), plus);
      canvas->DrawLine(gfx::PointF(c.x(), c.y() - 4.f),
                       gfx::PointF(c.x(), c.y() + 4.f), plus);
      return;
    }

    const gfx::ImageSkia img = gfx::CreateVectorIcon(
        *GetSpaceIcon(icon_).icon, 16, SkColorSetA(fg, 0xE6));
    canvas->DrawImageInt(img, (width() - img.width()) / 2,
                         (height() - img.height()) / 2);
  }

 private:
  std::string icon_ = "folder";
  bool chosen_ = false;
};

BEGIN_METADATA(SpaceIconPickerButton)
END_METADATA

// Rounded card container for the Space name row.
class NameCardRow : public views::View {
  METADATA_HEADER(NameCardRow, views::View)

 public:
  NameCardRow() = default;

  void OnPaint(gfx::Canvas* canvas) override {
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      const gfx::RectF r(GetLocalBounds());
      cc::PaintFlags bg;
      bg.setAntiAlias(true);
      bg.setColor(CardFillColor(cp, false));
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(
              SkRRect::MakeRectXY(gfx::RectFToSkRect(r), kRowRadius, kRowRadius)),
          bg);

      cc::PaintFlags border;
      border.setAntiAlias(true);
      border.setStyle(cc::PaintFlags::kStroke_Style);
      border.setStrokeWidth(1.f);
      border.setColor(SkColorSetA(cp->GetColor(ui::kColorIcon), 0x1A));
      gfx::RectF inset = r;
      inset.Inset(0.5f);
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
              gfx::RectFToSkRect(inset), kRowRadius - 0.5f, kRowRadius - 0.5f)),
          border);
    }
  }
};

BEGIN_METADATA(NameCardRow)
END_METADATA

// Small "(i)" info button with hover + click trigger.
class InfoHintButton : public views::Button {
  METADATA_HEADER(InfoHintButton, views::Button)

 public:
  explicit InfoHintButton(PressedCallback callback)
      : views::Button(std::move(callback)) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(20, 20));
    SetTooltipText(u"About Space isolation");
    GetViewAccessibility().SetName(u"About Space isolation");
    views::InstallCircleHighlightPathGenerator(this);
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const SkColor fg = cp->GetColor(GetState() == STATE_HOVERED
                                        ? ui::kColorIcon
                                        : ui::kColorIconSecondary);
    const gfx::PointF c(width() / 2.f, height() / 2.f);
    cc::PaintFlags ring;
    ring.setAntiAlias(true);
    ring.setStyle(cc::PaintFlags::kStroke_Style);
    ring.setStrokeWidth(1.2f);
    ring.setColor(SkColorSetA(fg, 0xAA));
    canvas->DrawCircle(c, 7.f, ring);

    cc::PaintFlags dot;
    dot.setAntiAlias(true);
    dot.setColor(SkColorSetA(fg, 0xCC));
    canvas->DrawCircle(gfx::PointF(c.x(), c.y() - 2.6f), 0.9f, dot);
    dot.setStrokeWidth(1.3f);
    dot.setStrokeCap(cc::PaintFlags::kRound_Cap);
    canvas->DrawLine(gfx::PointF(c.x(), c.y() - 0.3f),
                     gfx::PointF(c.x(), c.y() + 3.4f), dot);
  }
};

BEGIN_METADATA(InfoHintButton)
END_METADATA

// Rounded card row for "Profile [Default]" with trailing (i).
class ProfileInfoRow : public views::View {
  METADATA_HEADER(ProfileInfoRow, views::View)

 public:
  explicit ProfileInfoRow(views::Button::PressedCallback on_info) {
    SetPreferredSize(gfx::Size(0, kRowHeight));
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::TLBR(0, 10, 0, 8), 8));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    // Leading icon space (20px) + "Profile" label + "Default" pill + flex + (i)
    auto* icon_spacer = AddChildView(std::make_unique<views::View>());
    icon_spacer->SetPreferredSize(gfx::Size(18, 18));

    label_ = AddChildView(std::make_unique<views::Label>(u"Profile"));
    label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    label_->SetAutoColorReadabilityEnabled(false);

    badge_ = AddChildView(std::make_unique<views::Label>(u"Default"));
    badge_->SetFontList(gfx::FontList().DeriveWithSizeDelta(-1));
    badge_->SetAutoColorReadabilityEnabled(false);

    auto* flex = AddChildView(std::make_unique<views::View>());
    layout->SetFlexForView(flex, 1);

    info_btn_ = AddChildView(std::make_unique<InfoHintButton>(std::move(on_info)));
  }

  views::View* info_button() { return info_btn_; }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      label_->SetEnabledColor(cp->GetColor(ui::kColorMenuItemForeground));
      badge_->SetEnabledColor(cp->GetColor(ui::kColorIconSecondary));
    }
    SchedulePaint();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const gfx::RectF r(GetLocalBounds());
    cc::PaintFlags bg;
    bg.setAntiAlias(true);
    bg.setColor(CardFillColor(cp, false));
    canvas->DrawPath(
        gfx::SquircleOrRRectPath(
            SkRRect::MakeRectXY(gfx::RectFToSkRect(r), kRowRadius, kRowRadius)),
        bg);

    cc::PaintFlags border;
    border.setAntiAlias(true);
    border.setStyle(cc::PaintFlags::kStroke_Style);
    border.setStrokeWidth(1.f);
    border.setColor(SkColorSetA(cp->GetColor(ui::kColorIcon), 0x1A));
    gfx::RectF inset = r;
    inset.Inset(0.5f);
    canvas->DrawPath(
        gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
            gfx::RectFToSkRect(inset), kRowRadius - 0.5f, kRowRadius - 0.5f)),
        border);

    // Draw tiny smiley/profile glyph on the left.
    const SkColor fg = cp->GetColor(ui::kColorIconSecondary);
    const gfx::PointF c(19.f, height() / 2.f);
    cc::PaintFlags icon;
    icon.setAntiAlias(true);
    icon.setStyle(cc::PaintFlags::kStroke_Style);
    icon.setStrokeWidth(1.3f);
    icon.setColor(fg);
    canvas->DrawPath(
        gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
            SkRect::MakeXYWH(c.x() - 6.5f, c.y() - 6.5f, 13.f, 13.f), 4.f, 4.f)),
        icon);
    icon.setStyle(cc::PaintFlags::kFill_Style);
    canvas->DrawCircle(gfx::PointF(c.x() - 2.3f, c.y() - 1.5f), 0.9f, icon);
    canvas->DrawCircle(gfx::PointF(c.x() + 2.3f, c.y() - 1.5f), 0.9f, icon);
    SkPathBuilder smile;
    smile.moveTo(c.x() - 2.8f, c.y() + 1.5f);
    smile.quadTo(c.x(), c.y() + 3.8f, c.x() + 2.8f, c.y() + 1.5f);
    icon.setStyle(cc::PaintFlags::kStroke_Style);
    canvas->DrawPath(smile.detach(), icon);
  }

 private:
  raw_ptr<views::Label> label_ = nullptr;
  raw_ptr<views::Label> badge_ = nullptr;
  raw_ptr<InfoHintButton> info_btn_ = nullptr;
};

BEGIN_METADATA(ProfileInfoRow)
END_METADATA

// "Choose a Theme" button row with paintbrush icon and optional live color dot.
class ChooseThemeRowButton : public views::Button {
  METADATA_HEADER(ChooseThemeRowButton, views::Button)

 public:
  explicit ChooseThemeRowButton(PressedCallback callback)
      : views::Button(std::move(callback)) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(0, kRowHeight));
    GetViewAccessibility().SetName(u"Choose a Theme");
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  kRowRadius);

    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::TLBR(0, 36, 0, 12), 8));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    label_ = AddChildView(std::make_unique<views::Label>(u"Choose a Theme"));
    label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    label_->SetAutoColorReadabilityEnabled(false);
    label_->SetCanProcessEventsWithinSubtree(false);
    layout->SetFlexForView(label_, 1);
  }

  void SetPreviewColor(std::optional<SkColor> color) {
    color_ = color;
    SchedulePaint();
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      label_->SetEnabledColor(cp->GetColor(ui::kColorMenuItemForeground));
    }
    SchedulePaint();
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    cc::PaintFlags bg;
    bg.setAntiAlias(true);
    bg.setColor(CardFillColor(cp, hovered));
    canvas->DrawPath(
        gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
            gfx::RectFToSkRect(gfx::RectF(GetLocalBounds())), kRowRadius,
            kRowRadius)),
        bg);

    cc::PaintFlags border;
    border.setAntiAlias(true);
    border.setStyle(cc::PaintFlags::kStroke_Style);
    border.setStrokeWidth(1.f);
    border.setColor(SkColorSetA(cp->GetColor(ui::kColorIcon), 0x1A));
    gfx::RectF inset(GetLocalBounds());
    inset.Inset(0.5f);
    canvas->DrawPath(
        gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
            gfx::RectFToSkRect(inset), kRowRadius - 0.5f, kRowRadius - 0.5f)),
        border);

    // Paintbrush glyph on the left.
    const SkColor fg = cp->GetColor(ui::kColorIconSecondary);
    const gfx::PointF c(19.f, height() / 2.f);
    cc::PaintFlags brush;
    brush.setAntiAlias(true);
    brush.setStyle(cc::PaintFlags::kStroke_Style);
    brush.setStrokeWidth(1.4f);
    brush.setStrokeCap(cc::PaintFlags::kRound_Cap);
    brush.setColor(fg);
    canvas->DrawLine(gfx::PointF(c.x() - 4.f, c.y() + 4.f),
                     gfx::PointF(c.x() + 5.f, c.y() - 5.f), brush);
    cc::PaintFlags tip;
    tip.setAntiAlias(true);
    tip.setColor(color_.value_or(fg));
    canvas->DrawCircle(gfx::PointF(c.x() - 4.5f, c.y() + 4.5f), 2.3f, tip);

    if (color_) {
      cc::PaintFlags dot;
      dot.setAntiAlias(true);
      dot.setColor(*color_);
      canvas->DrawCircle(gfx::PointF(width() - 18.f, height() / 2.f), 6.f, dot);
    }
  }

 private:
  raw_ptr<views::Label> label_ = nullptr;
  std::optional<SkColor> color_;
};

BEGIN_METADATA(ChooseThemeRowButton)
END_METADATA

// Full-width primary squircle footer button ("Create Space" / "Save").
class PrimarySquircleButton : public views::Button {
  METADATA_HEADER(PrimarySquircleButton, views::Button)

 public:
  PrimarySquircleButton(std::u16string text, PressedCallback callback)
      : views::Button(std::move(callback)) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(0, 36));
    GetViewAccessibility().SetName(text);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  kRowRadius);

    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal));
    layout->set_main_axis_alignment(
        views::BoxLayout::MainAxisAlignment::kCenter);
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    label_ = AddChildView(std::make_unique<views::Label>(std::move(text)));
    label_->SetFontList(
        gfx::FontList().DeriveWithWeight(gfx::Font::Weight::MEDIUM));
    label_->SetAutoColorReadabilityEnabled(false);
    label_->SetCanProcessEventsWithinSubtree(false);
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    UpdateColors();
  }

  void StateChanged(ButtonState old_state) override {
    views::Button::StateChanged(old_state);
    UpdateColors();
    SchedulePaint();
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const bool enabled = GetEnabled();
    SkColor fill = cp->GetColor(ui::kColorButtonBackgroundProminent);
    if (!enabled) {
      fill = SkColorSetA(fill, 0x55);
    } else if (GetState() == STATE_PRESSED) {
      fill = color_utils::AlphaBlend(SK_ColorBLACK, fill, 0.14f);
    } else if (GetState() == STATE_HOVERED) {
      fill = color_utils::AlphaBlend(SK_ColorWHITE, fill, 0.08f);
    }
    cc::PaintFlags bg;
    bg.setAntiAlias(true);
    bg.setColor(fill);
    canvas->DrawPath(
        gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
            gfx::RectFToSkRect(gfx::RectF(GetLocalBounds())), kRowRadius,
            kRowRadius)),
        bg);

    cc::PaintFlags border;
    border.setAntiAlias(true);
    border.setStyle(cc::PaintFlags::kStroke_Style);
    border.setStrokeWidth(1.f);
    border.setColor(SkColorSetA(cp->GetColor(ui::kColorIcon), 0x1A));
    gfx::RectF inset(GetLocalBounds());
    inset.Inset(0.5f);
    canvas->DrawPath(
        gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
            gfx::RectFToSkRect(inset), kRowRadius - 0.5f, kRowRadius - 0.5f)),
        border);
  }

 private:
  void UpdateColors() {
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      SkColor fg = cp->GetColor(ui::kColorButtonForegroundProminent);
      if (!GetEnabled()) {
        fg = SkColorSetA(fg, 0x77);
      }
      label_->SetEnabledColor(fg);
    }
  }

  raw_ptr<views::Label> label_ = nullptr;
};

BEGIN_METADATA(PrimarySquircleButton)
END_METADATA

// Subtle text button ("Cancel").
class CancelLinkButton : public views::Button {
  METADATA_HEADER(CancelLinkButton, views::Button)

 public:
  explicit CancelLinkButton(PressedCallback callback)
      : views::Button(std::move(callback)) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(0, 30));
    GetViewAccessibility().SetName(u"Cancel");
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), 8);

    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal));
    layout->set_main_axis_alignment(
        views::BoxLayout::MainAxisAlignment::kCenter);
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    label_ = AddChildView(std::make_unique<views::Label>(u"Cancel"));
    label_->SetAutoColorReadabilityEnabled(false);
    label_->SetCanProcessEventsWithinSubtree(false);
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      label_->SetEnabledColor(cp->GetColor(ui::kColorIconSecondary));
    }
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    if (GetState() == STATE_HOVERED || GetState() == STATE_PRESSED) {
      if (const ui::ColorProvider* cp = GetColorProvider()) {
        cc::PaintFlags bg;
        bg.setAntiAlias(true);
        bg.setColor(cp->GetColor(kColorToolbarInkDropHover));
        canvas->DrawPath(
            gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
                gfx::RectFToSkRect(gfx::RectF(GetLocalBounds())), 8.f, 8.f)),
            bg);
      }
    }
  }

 private:
  raw_ptr<views::Label> label_ = nullptr;
};

BEGIN_METADATA(CancelLinkButton)
END_METADATA

// Small icon cell inside the anchored Icon Picker popover.
class IconGridCell : public views::Button {
  METADATA_HEADER(IconGridCell, views::Button)

 public:
  IconGridCell(const SpaceIcon& icon, bool selected, PressedCallback callback)
      : views::Button(std::move(callback)),
        icon_(icon.icon),
        selected_(selected) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(kIconCellSize, kIconCellSize));
    SetTooltipText(base::UTF8ToUTF16(icon.label));
    GetViewAccessibility().SetName(base::UTF8ToUTF16(icon.label));
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), 8);
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const gfx::RectF r(GetLocalBounds());
    if (selected_) {
      cc::PaintFlags bg;
      bg.setAntiAlias(true);
      bg.setColor(cp->GetColor(ui::kColorSysTonalContainer));
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(
              SkRRect::MakeRectXY(gfx::RectFToSkRect(r), 8.f, 8.f)),
          bg);
    } else if (GetState() == STATE_HOVERED || GetState() == STATE_PRESSED) {
      cc::PaintFlags bg;
      bg.setAntiAlias(true);
      bg.setColor(cp->GetColor(kColorToolbarInkDropHover));
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(
              SkRRect::MakeRectXY(gfx::RectFToSkRect(r), 8.f, 8.f)),
          bg);
    }
    const gfx::ImageSkia img = gfx::CreateVectorIcon(
        *icon_, 17,
        cp->GetColor(selected_ ? ui::kColorSysOnTonalContainer
                               : ui::kColorIconSecondary));
    canvas->DrawImageInt(img, (width() - img.width()) / 2,
                         (height() - img.height()) / 2);
  }

 private:
  raw_ptr<const gfx::VectorIcon> icon_;
  const bool selected_;
};

BEGIN_METADATA(IconGridCell)
END_METADATA

}  // namespace

RippleCreateSpaceView::RippleCreateSpaceView(
    BrowserWindowInterface* browser,
    RippleSpaceController* controller,
    std::optional<Space> edit_space,
    base::RepeatingClosure on_done)
    : browser_(browser),
      controller_(controller ? controller->GetWeakPtr() : nullptr),
      edit_space_(std::move(edit_space)),
      on_done_(std::move(on_done)) {
  AddAccelerator(ui::Accelerator(ui::VKEY_ESCAPE, ui::EF_NONE));
  const auto icons = GetSpaceIcons();
  if (edit_space_) {
    icon_ = edit_space_->icon;
    icon_chosen_ = true;
    color_ = edit_space_->color;
  } else {
    icon_ = icons.size() > 1 ? std::string(icons[1].key) : std::string("home");
    icon_chosen_ = false;
    color_.reset();
  }

  auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical,
      gfx::Insets::TLBR(14, 12, 14, 12), 10));
  layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);

  auto* top_spacer = AddChildView(std::make_unique<views::View>());
  layout->SetFlexForView(top_spacer, 1);

  // Hero illustration + title + subtitle.
  auto* hero_wrap = AddChildView(std::make_unique<views::View>());
  auto* hero_layout =
      hero_wrap->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kVertical,
          gfx::Insets::TLBR(4, 4, 8, 4), 6));
  hero_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);

  auto* hero = hero_wrap->AddChildView(std::make_unique<SpaceCardsHero>());
  hero->SetAccent(color_);

  title_label_ = hero_wrap->AddChildView(std::make_unique<views::Label>(
      edit_space_ ? u"Edit Space" : u"Create a Space"));
  title_label_->SetFontList(
      gfx::FontList().Derive(2, gfx::Font::NORMAL, gfx::Font::Weight::SEMIBOLD));
  title_label_->SetHorizontalAlignment(gfx::ALIGN_CENTER);
  title_label_->SetAutoColorReadabilityEnabled(false);

  subtitle_label_ = hero_wrap->AddChildView(std::make_unique<views::Label>(
      u"Separate your tabs for life, work, projects, and more."));
  subtitle_label_->SetFontList(gfx::FontList().DeriveWithSizeDelta(-1));
  subtitle_label_->SetMultiLine(true);
  subtitle_label_->SetHorizontalAlignment(gfx::ALIGN_CENTER);
  subtitle_label_->SetAutoColorReadabilityEnabled(false);

  // Row 1: [icon] [Space name...]
  auto* name_row = AddChildView(std::make_unique<NameCardRow>());
  name_row->SetPreferredSize(gfx::Size(0, kRowHeight));
  auto* name_layout =
      name_row->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal,
          gfx::Insets::TLBR(0, 8, 0, 8), 8));
  name_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);

  auto* icon_btn =
      name_row->AddChildView(std::make_unique<SpaceIconPickerButton>(
          base::BindRepeating(&RippleCreateSpaceView::OpenIconPicker,
                              base::Unretained(this))));
  icon_btn->SetIcon(icon_, icon_chosen_);
  icon_button_ = icon_btn;

  name_field_ = name_row->AddChildView(std::make_unique<views::Textfield>());
  name_field_->SetBorder(nullptr);
  name_field_->SetBackgroundEnabled(false);
  name_field_->SetPlaceholderText(u"Space name...");
  name_field_->GetViewAccessibility().SetName(u"Space name");
  name_field_->set_controller(this);
  if (edit_space_) {
    name_field_->SetText(edit_space_->name);
  }
  name_layout->SetFlexForView(name_field_, 1);

  // Row 2: Profile [Default] (i)
  if (!edit_space_) {
    auto* profile_row = AddChildView(std::make_unique<ProfileInfoRow>(
        base::BindRepeating(&RippleCreateSpaceView::ShowProfileInfo,
                            base::Unretained(this))));
    info_button_ = profile_row->info_button();
  }

  // Row 3: Choose a Theme
  auto* theme_btn =
      AddChildView(std::make_unique<ChooseThemeRowButton>(base::BindRepeating(
          &RippleCreateSpaceView::OpenThemePicker, base::Unretained(this))));
  theme_btn->SetPreviewColor(color_);
  theme_row_ = theme_btn;

  // Spacer pushing Create/Cancel to the bottom of the sidebar.
  auto* spacer = AddChildView(std::make_unique<views::View>());
  layout->SetFlexForView(spacer, 1);

  // Footer: Primary Create Space + Cancel.
  auto* footer = AddChildView(std::make_unique<views::View>());
  auto* footer_layout =
      footer->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kVertical, gfx::Insets(), 6));
  footer_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);

  auto* create_btn = footer->AddChildView(std::make_unique<PrimarySquircleButton>(
      edit_space_ ? u"Save Changes" : u"Create Space",
      base::BindRepeating(&RippleCreateSpaceView::Submit,
                          base::Unretained(this))));
  create_btn->SetEnabled(
      !base::TrimWhitespace(name_field_->GetText(), base::TRIM_ALL).empty());
  create_button_ = create_btn;

  cancel_button_ =
      footer->AddChildView(std::make_unique<CancelLinkButton>(base::BindRepeating(
          &RippleCreateSpaceView::Cancel, base::Unretained(this))));
}

RippleCreateSpaceView::~RippleCreateSpaceView() {
  ClosePopovers();
  if (!submitted_ && controller_) {
    controller_->ApplyTint();
  }
}

void RippleCreateSpaceView::FocusNameField() {
  if (name_field_) {
    name_field_->RequestFocus();
  }
}

void RippleCreateSpaceView::OnThemeChanged() {
  views::View::OnThemeChanged();
  if (const ui::ColorProvider* cp = GetColorProvider()) {
    const SkColor fg = cp->GetColor(ui::kColorMenuItemForeground);
    title_label_->SetEnabledColor(fg);
    subtitle_label_->SetEnabledColor(cp->GetColor(ui::kColorIconSecondary));
  }
}

bool RippleCreateSpaceView::AcceleratorPressed(
    const ui::Accelerator& accelerator) {
  if (accelerator.key_code() == ui::VKEY_ESCAPE) {
    Cancel();
    return true;
  }
  return views::View::AcceleratorPressed(accelerator);
}

void RippleCreateSpaceView::ContentsChanged(
    views::Textfield* sender,
    const std::u16string& new_contents) {
  if (create_button_) {
    create_button_->SetEnabled(
        !base::TrimWhitespace(new_contents, base::TRIM_ALL).empty());
  }
}

bool RippleCreateSpaceView::HandleKeyEvent(views::Textfield* sender,
                                           const ui::KeyEvent& key_event) {
  if (key_event.type() != ui::EventType::kKeyPressed) {
    return false;
  }
  if (key_event.key_code() == ui::VKEY_RETURN) {
    Submit();
    return true;
  }
  if (key_event.key_code() == ui::VKEY_ESCAPE) {
    Cancel();
    return true;
  }
  return false;
}

void RippleCreateSpaceView::OpenIconPicker() {
  ClosePopovers();
  if (!icon_button_) {
    return;
  }
  auto content = std::make_unique<views::View>();
  content->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical, gfx::Insets(4), 3));
  const auto icons = GetSpaceIcons();
  views::View* row = nullptr;
  for (size_t i = 1, n = 0; i < icons.size(); ++i, ++n) {
    if (n % kIconGridColumns == 0) {
      row = content->AddChildView(std::make_unique<views::View>());
      row->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal, gfx::Insets(), 3));
    }
    const std::string key = icons[i].key;
    row->AddChildView(std::make_unique<IconGridCell>(
        icons[i], key == icon_,
        base::BindRepeating(
            [](RippleCreateSpaceView* self, std::string key) {
              self->icon_ = std::move(key);
              self->icon_chosen_ = true;
              static_cast<SpaceIconPickerButton*>(self->icon_button_.get())
                  ->SetIcon(self->icon_, true);
              self->ClosePopovers();
            },
            base::Unretained(this), key)));
  }

  auto delegate = std::make_unique<views::BubbleDialogDelegate>(
      icon_button_, views::BubbleBorder::LEFT_TOP);
  delegate->SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
  delegate->set_margins(gfx::Insets(6));
  delegate->set_corner_radius(12);
  delegate->SetContentsView(std::move(content));
  views::Widget* widget = views::BubbleDialogDelegate::CreateBubbleDeprecated(
      std::move(delegate), views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET);
  icon_widget_ = widget->GetWeakPtr();
  widget->Show();
}

void RippleCreateSpaceView::OpenThemePicker() {
  ClosePopovers();
  if (!theme_row_) {
    return;
  }
  if (views::Widget* widget = ShowThemePickerPopover(
          theme_row_, browser_, color_,
          base::BindRepeating(&RippleCreateSpaceView::OnPreviewColorChanged,
                              base::Unretained(this)))) {
    theme_widget_ = widget->GetWeakPtr();
  }
}

void RippleCreateSpaceView::ShowProfileInfo() {
  ClosePopovers();
  if (!info_button_) {
    return;
  }
  auto label = std::make_unique<views::Label>(
      u"Each Space gets its own isolated container for separate logins, "
      u"cookies, and browsing data.");
  label->SetMultiLine(true);
  label->SetMaximumWidth(210);
  label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  label->SetFontList(gfx::FontList().DeriveWithSizeDelta(-1));

  auto delegate = std::make_unique<views::BubbleDialogDelegate>(
      info_button_, views::BubbleBorder::LEFT_CENTER);
  delegate->SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
  delegate->set_margins(gfx::Insets(10));
  delegate->set_corner_radius(10);
  delegate->SetContentsView(std::move(label));
  views::Widget* widget = views::BubbleDialogDelegate::CreateBubbleDeprecated(
      std::move(delegate), views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET);
  info_widget_ = widget->GetWeakPtr();
  widget->Show();
}

void RippleCreateSpaceView::OnPreviewColorChanged(
    std::optional<SkColor> color) {
  color_ = color;
  static_cast<ChooseThemeRowButton*>(theme_row_.get())
      ->SetPreviewColor(color_);
  ApplyPreviewTint(color_);
}

void RippleCreateSpaceView::Submit() {
  const std::u16string trimmed(
      base::TrimWhitespace(name_field_->GetText(), base::TRIM_ALL));
  if (trimmed.empty()) {
    return;
  }
  submitted_ = true;
  ClosePopovers();
  if (controller_) {
    if (edit_space_) {
      controller_->RenameSpace(edit_space_->id, trimmed);
      controller_->SetSpaceIcon(edit_space_->id, icon_);
      controller_->SetSpaceColor(edit_space_->id, color_);
    } else {
      controller_->CreateSpace(trimmed, icon_, color_);
    }
  }
  on_done_.Run();
}

void RippleCreateSpaceView::Cancel() {
  ClosePopovers();
  if (controller_) {
    controller_->ApplyTint();
  }
  on_done_.Run();
}

void RippleCreateSpaceView::ClosePopovers() {
  auto close_if_open = [](base::WeakPtr<views::Widget>& w) {
    if (w && !w->IsClosed()) {
      w->Close();
    }
    w.reset();
  };
  close_if_open(icon_widget_);
  close_if_open(theme_widget_);
  close_if_open(info_widget_);
}

void RippleCreateSpaceView::ApplyPreviewTint(std::optional<SkColor> color) {
  if (!browser_ || !browser_->GetWindow()) {
    return;
  }
  if (views::Widget* w = views::Widget::GetWidgetForNativeWindow(
          browser_->GetWindow()->GetNativeWindow())) {
    w->SetUserColorOverride(color);
  }
}

BEGIN_METADATA(RippleCreateSpaceView)
END_METADATA

}  // namespace ripple
