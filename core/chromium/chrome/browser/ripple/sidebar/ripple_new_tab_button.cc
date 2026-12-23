// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_new_tab_button.h"

#include "base/functional/bind.h"
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/ripple/sidebar/ripple_press_animation.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"

namespace ripple {

namespace {
constexpr int kIconSize = 15;
constexpr int kIconLabelGap = 8;
}  // namespace

RippleNewTabButton::RippleNewTabButton(BrowserWindowInterface* browser)
    : views::Button(base::BindRepeating(
          [](BrowserWindowInterface* browser) {
            if (browser) {
              chrome::NewTab(browser, NewTabTypes::kNewTabButton);
            }
          },
          browser)),
      browser_(browser) {
  SetFocusBehavior(FocusBehavior::ALWAYS);
  SetNotifyEnterExitOnChild(true);
  SetTooltipText(u"New Tab (⌘T)");
  GetViewAccessibility().SetName(u"New Tab");
  views::InstallRoundRectHighlightPathGenerator(
      this, gfx::Insets(),
      GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius));

  auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kHorizontal,
      gfx::Insets::TLBR(0, 8, 0, 8), kIconLabelGap));
  layout->set_main_axis_alignment(
      views::BoxLayout::MainAxisAlignment::kCenter);
  layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);

  icon_ = AddChildView(std::make_unique<views::ImageView>());
  icon_->SetCanProcessEventsWithinSubtree(false);

  label_ = AddChildView(std::make_unique<views::Label>(u"New Tab"));
  label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  label_->SetElideBehavior(gfx::ELIDE_TAIL);
  label_->SetAutoColorReadabilityEnabled(false);
  label_->SetSubpixelRenderingEnabled(false);
  label_->SetCanProcessEventsWithinSubtree(false);
}

RippleNewTabButton::~RippleNewTabButton() = default;

void RippleNewTabButton::SetCollapsed(bool collapsed) {
  if (collapsed_ == collapsed) {
    return;
  }
  collapsed_ = collapsed;
  label_->SetVisible(!collapsed_);
  InvalidateLayout();
}

gfx::Size RippleNewTabButton::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  const int height = GetLayoutConstant(LayoutConstant::kVerticalTabHeight);
  const int width =
      available_size.width().is_bounded() ? available_size.width().value() : 0;
  return gfx::Size(width, height);
}

void RippleNewTabButton::AddedToWidget() {
  views::Button::AddedToWidget();
  if (views::Widget* widget = GetWidget()) {
    widget_observation_.Observe(widget);
  }
  UpdateColors();
}

void RippleNewTabButton::RemovedFromWidget() {
  widget_observation_.Reset();
  views::Button::RemovedFromWidget();
}

void RippleNewTabButton::OnThemeChanged() {
  views::Button::OnThemeChanged();
  UpdateColors();
}

void RippleNewTabButton::PaintButtonContents(gfx::Canvas* canvas) {
  if (const ui::ColorProvider* cp = GetColorProvider()) {
    const bool is_active = !GetWidget() || GetWidget()->IsActive();
    const SkColor bg = cp->GetColor(
        is_active ? kColorTabBackgroundActiveFrameActive
                  : kColorTabBackgroundActiveFrameInactive);
    cc::PaintFlags fill;
    fill.setAntiAlias(true);
    const ButtonState state = GetState();
    const U8CPU alpha = state == STATE_PRESSED
                            ? 0x8A
                            : (state == STATE_HOVERED ? 0x60 : 0x3C);
    fill.setColor(SkColorSetA(bg, alpha));
    const float radius = static_cast<float>(
        GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius));
    canvas->DrawRoundRect(gfx::RectF(GetLocalBounds()), radius, fill);
  }
}

void RippleNewTabButton::StateChanged(ButtonState old_state) {
  views::Button::StateChanged(old_state);
  const bool now_pressed = GetState() == STATE_PRESSED;
  const bool was_pressed = old_state == STATE_PRESSED;
  if (now_pressed != was_pressed) {
    ApplyZenPressScale(this, now_pressed, 0.985f);
  }
  UpdateColors();
  SchedulePaint();
}

void RippleNewTabButton::OnWidgetActivationChanged(views::Widget* widget,
                                                   bool active) {
  UpdateColors();
  SchedulePaint();
}

void RippleNewTabButton::UpdateColors() {
  const ui::ColorProvider* cp = GetColorProvider();
  if (!cp) {
    return;
  }
  const bool is_active = !GetWidget() || GetWidget()->IsActive();
  const bool hovered = GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
  const SkColor fg = cp->GetColor(
      hovered ? (is_active ? kColorTabForegroundActiveFrameActive
                           : kColorTabForegroundActiveFrameInactive)
              : (is_active ? kColorTabForegroundInactiveFrameActive
                           : kColorTabForegroundInactiveFrameInactive));
  const SkColor muted = hovered ? fg : SkColorSetA(fg, 0xB8);
  icon_->SetImage(ui::ImageModel::FromVectorIcon(kAddIcon, muted, kIconSize));
  label_->SetEnabledColor(muted);
}

BEGIN_METADATA(RippleNewTabButton)
END_METADATA

}  // namespace ripple
