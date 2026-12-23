// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_space_header_view.h"

#include <algorithm>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/time/time.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/ripple/sidebar/ripple_space_icons.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/events/event.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/image/canvas_image_source.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"

namespace ripple {

namespace {

constexpr int kCompactHeight = 16;
constexpr int kSpaceIconSize = 13;
constexpr base::TimeDelta kUndoWindow = base::Seconds(6);

// Crisp Retina-sharp downward arrow (↓) matching Arc's "↓ Clear" button.
class DownArrowImageSource : public gfx::CanvasImageSource {
 public:
  explicit DownArrowImageSource(SkColor color)
      : gfx::CanvasImageSource(gfx::Size(10, 10)), color_(color) {}

  void Draw(gfx::Canvas* canvas) override {
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(color_);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1.25f);
    flags.setStrokeCap(cc::PaintFlags::kRound_Cap);
    flags.setStrokeJoin(cc::PaintFlags::kRound_Join);

    // Vertical shaft.
    canvas->DrawLine(gfx::PointF(5.0f, 1.5f), gfx::PointF(5.0f, 8.25f), flags);
    // Arrowhead chevron.
    canvas->DrawLine(gfx::PointF(2.25f, 5.5f), gfx::PointF(5.0f, 8.25f), flags);
    canvas->DrawLine(gfx::PointF(7.75f, 5.5f), gfx::PointF(5.0f, 8.25f), flags);
  }

 private:
  SkColor color_;
};

// Compact Arc-style "↓ Clear" / "Undo" button with subpixel rendering disabled
// so it paints cleanly over the translucent macOS vibrancy sidebar.
class ClearPillButton : public views::LabelButton {
  METADATA_HEADER(ClearPillButton, views::LabelButton)

 public:
  ClearPillButton(PressedCallback callback,
                  const std::u16string& text,
                  base::RepeatingClosure on_focus_changed)
      : views::LabelButton(std::move(callback), text),
        on_focus_changed_(std::move(on_focus_changed)) {
    SetBorder(views::CreateEmptyBorder(gfx::Insets::TLBR(0, 4, 0, 2)));
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetMinSize(gfx::Size(0, 16));
    SetImageLabelSpacing(5);
    label()->SetFontList(
        gfx::FontList().DeriveWithSizeDelta(-2).DeriveWithWeight(
            gfx::Font::Weight::MEDIUM));
    label()->SetSubpixelRenderingEnabled(false);
    label()->SetAutoColorReadabilityEnabled(false);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), 5);
  }

  void OnFocus() override {
    views::LabelButton::OnFocus();
    if (on_focus_changed_) {
      on_focus_changed_.Run();
    }
  }

  void OnBlur() override {
    views::LabelButton::OnBlur();
    if (on_focus_changed_) {
      on_focus_changed_.Run();
    }
  }

 private:
  base::RepeatingClosure on_focus_changed_;
};

BEGIN_METADATA(ClearPillButton)
END_METADATA

}  // namespace

RippleSpaceHeaderView::RippleSpaceHeaderView(
    BrowserWindowInterface* browser,
    base::RepeatingClosure on_active_space_changed)
    : browser_(browser),
      on_active_space_changed_(std::move(on_active_space_changed)) {
  SetNotifyEnterExitOnChild(true);
  auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kHorizontal,
      gfx::Insets::TLBR(0, 2, 0, 2), 5));
  layout->set_main_axis_alignment(views::BoxLayout::MainAxisAlignment::kStart);
  layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);

  icon_ = AddChildView(std::make_unique<views::ImageView>());
  icon_->SetCanProcessEventsWithinSubtree(false);
  icon_->SetVisible(!collapsed_);

  title_ = AddChildView(std::make_unique<views::Label>());
  title_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  title_->SetElideBehavior(gfx::ELIDE_TAIL);
  title_->SetAutoColorReadabilityEnabled(false);
  title_->SetSubpixelRenderingEnabled(false);
  title_->SetFontList(gfx::FontList().DeriveWithSizeDelta(-1).DeriveWithWeight(
      gfx::Font::Weight::MEDIUM));
  title_->SetVisible(!collapsed_);
  layout->SetFlexForView(title_, 1);

  clear_button_ = AddChildView(std::make_unique<ClearPillButton>(
      base::BindRepeating(&RippleSpaceHeaderView::OnClearOrUndoPressed,
                          base::Unretained(this)),
      u"Clear",
      base::BindRepeating(&RippleSpaceHeaderView::UpdateClearButtonState,
                          base::Unretained(this))));
  clear_button_->SetTooltipText(u"Close this Space's unpinned tabs");
  clear_button_->SetPaintToLayer();
  clear_button_->layer()->SetFillsBoundsOpaquely(false);
  clear_button_->layer()->SetOpacity(0.0f);
  clear_button_->SetVisible(false);
}

RippleSpaceHeaderView::~RippleSpaceHeaderView() {
  if (controller_) {
    controller_->RemoveObserver(this);
  }
}

// static
bool RippleSpaceHeaderView::ShouldShow(BrowserWindowInterface* browser) {
  return RippleSpaceController::From(browser) != nullptr;
}

bool RippleSpaceHeaderView::HasActionAvailable() const {
  return last_cleared_count_ > 0 ||
         (controller_ && controller_->CanClearActiveSpace());
}

void RippleSpaceHeaderView::SetSidebarHovered(bool hovered) {
  if (sidebar_hovered_ == hovered) {
    return;
  }
  sidebar_hovered_ = hovered;
  UpdateClearButtonState();
}

void RippleSpaceHeaderView::SetCollapsed(bool collapsed) {
  if (collapsed_ == collapsed) {
    return;
  }
  collapsed_ = collapsed;
  if (icon_) {
    icon_->SetVisible(!collapsed_ && !IsHomeSpace());
  }
  if (title_) {
    title_->SetVisible(!collapsed_);
  }
  UpdateClearButtonState();
  InvalidateLayout();
}

void RippleSpaceHeaderView::AddedToWidget() {
  Attach();
}

void RippleSpaceHeaderView::Attach() {
  if (controller_) {
    return;
  }
  if (RippleSpaceController* controller =
          RippleSpaceController::From(browser_)) {
    controller_ = controller->GetWeakPtr();
    controller->AddObserver(this);
  }
  Update();
}

void RippleSpaceHeaderView::OnSpacesChanged() {
  Update();
}

void RippleSpaceHeaderView::OnActiveSpaceChanged() {
  ExpireUndo();
  Update();
  if (on_active_space_changed_) {
    on_active_space_changed_.Run();
  }
}

void RippleSpaceHeaderView::OnSpaceTabsChanged() {
  UpdateClearButtonState();
}

void RippleSpaceHeaderView::OnClearOrUndoPressed() {
  if (!controller_) {
    return;
  }
  if (last_cleared_count_ > 0) {
    const int count = last_cleared_count_;
    ExpireUndo();
    controller_->UndoClearActiveSpace(count);
    return;
  }
  const int closed = controller_->ClearActiveSpace();
  if (closed > 0) {
    last_cleared_count_ = closed;
    undo_timer_.Start(FROM_HERE, kUndoWindow, this,
                      &RippleSpaceHeaderView::ExpireUndo);
    UpdateClearButtonState();
  }
}

void RippleSpaceHeaderView::ExpireUndo() {
  undo_timer_.Stop();
  if (last_cleared_count_ != 0) {
    last_cleared_count_ = 0;
    UpdateClearButtonState();
  }
}

void RippleSpaceHeaderView::UpdateClearButtonState() {
  if (collapsed_) {
    if (clear_button_->GetVisible()) {
      clear_button_->SetVisible(false);
      InvalidateLayout();
    }
    return;
  }
  const bool has_undo = last_cleared_count_ > 0;
  const bool can_clear = controller_ && controller_->CanClearActiveSpace();
  const bool available = has_undo || can_clear;
  const bool visually_active =
      has_undo ||
      ((sidebar_hovered_ || hovered_ || clear_button_->HasFocus()) &&
       can_clear);

  clear_button_->SetText(has_undo ? u"Undo" : u"Clear");
  clear_button_->SetTooltipText(
      has_undo ? u"Restore the tabs you just closed"
               : u"Close this Space's unpinned tabs");
  if (const ui::ColorProvider* colors = GetColorProvider()) {
    const SkColor muted =
        SkColorSetA(colors->GetColor(kColorTabForegroundActiveFrameActive),
                    0x80);
    const SkColor bright =
        colors->GetColor(kColorTabForegroundActiveFrameActive);
    clear_button_->SetEnabledTextColors(muted);
    clear_button_->SetTextColor(views::Button::STATE_HOVERED, bright);
    clear_button_->SetTextColor(views::Button::STATE_PRESSED, bright);
    if (has_undo) {
      clear_button_->SetImageModel(views::Button::STATE_NORMAL,
                                   ui::ImageModel());
      clear_button_->SetImageModel(views::Button::STATE_HOVERED,
                                   ui::ImageModel());
      clear_button_->SetImageModel(views::Button::STATE_PRESSED,
                                   ui::ImageModel());
    } else {
      const ui::ImageModel muted_arrow = ui::ImageModel::FromImageSkia(
          gfx::CanvasImageSource::MakeImageSkia<DownArrowImageSource>(muted));
      const ui::ImageModel bright_arrow = ui::ImageModel::FromImageSkia(
          gfx::CanvasImageSource::MakeImageSkia<DownArrowImageSource>(bright));
      clear_button_->SetImageModel(views::Button::STATE_NORMAL, muted_arrow);
      clear_button_->SetImageModel(views::Button::STATE_HOVERED, bright_arrow);
      clear_button_->SetImageModel(views::Button::STATE_PRESSED, bright_arrow);
    }
  }

  if (clear_button_->GetVisible() != available) {
    clear_button_->SetVisible(available);
    InvalidateLayout();
  }
  if (clear_button_->layer()) {
    clear_button_->layer()->SetOpacity(visually_active ? 1.0f : 0.0f);
  }
  SchedulePaint();
}

void RippleSpaceHeaderView::UpdateSpaceIcon() {
  if (!icon_ || IsHomeSpace()) {
    return;
  }
  const ui::ColorProvider* colors = GetColorProvider();
  if (!colors) {
    return;
  }
  const std::string icon_key =
      controller_ ? controller_->GetActiveSpace().icon : std::string();
  const SkColor fg = SkColorSetA(
      colors->GetColor(kColorTabForegroundActiveFrameActive), 0xB8);
  icon_->SetImage(ui::ImageModel::FromVectorIcon(
      *GetSpaceIcon(icon_key).icon, fg, kSpaceIconSize));
}

bool RippleSpaceHeaderView::IsHomeSpace() const {
  return !controller_ || controller_->GetActiveSpace().id == kHomeSpaceId;
}

void RippleSpaceHeaderView::Update() {
  const bool is_home = IsHomeSpace();
  const std::u16string name =
      controller_ ? controller_->GetActiveSpace().name : u"Home";
  if (title_) {
    // Keep the label visible as the flex spacer so Clear stays right-aligned,
    // while omitting "Home" text on the default Space.
    title_->SetText(is_home ? std::u16string() : name);
    title_->SetVisible(!collapsed_);
  }
  if (icon_) {
    icon_->SetVisible(!collapsed_ && !is_home);
    if (!is_home) {
      UpdateSpaceIcon();
    }
  }
  GetViewAccessibility().SetName(name);
  OnSpaceTabsChanged();
  InvalidateLayout();
  SchedulePaint();
}

void RippleSpaceHeaderView::OnThemeChanged() {
  views::View::OnThemeChanged();
  if (const ui::ColorProvider* colors = GetColorProvider()) {
    title_->SetEnabledColor(
        colors->GetColor(kColorTabForegroundActiveFrameActive));
  }
  UpdateSpaceIcon();
  UpdateClearButtonState();
}

gfx::Size RippleSpaceHeaderView::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  const int width =
      available_size.width().is_bounded() ? available_size.width().value() : 0;
  return gfx::Size(width, collapsed_ ? 9 : kCompactHeight);
}

void RippleSpaceHeaderView::OnPaint(gfx::Canvas* canvas) {
  views::View::OnPaint(canvas);
  const ui::ColorProvider* colors = GetColorProvider();
  if (!colors) {
    return;
  }
  const SkColor foreground =
      colors->GetColor(kColorTabForegroundActiveFrameActive);
  if (collapsed_) {
    if (width() > 8) {
      canvas->FillRect(gfx::Rect(4, height() / 2, width() - 8, 1),
                       SkColorSetA(foreground, 0x26));
    }
    return;
  }
  // Start the hairline cleanly after the Space name and stop it to the left
  // of the visible "↓ Clear" / "Undo" button.
  int line_start = 2;
  if (title_ && title_->GetVisible() && !title_->GetText().empty()) {
    const int text_width = std::min(
        title_->width(),
        title_->GetPreferredSize(views::SizeBounds(title_->width(), {}))
            .width());
    line_start = title_->x() + text_width + 8;
  } else if (icon_ && icon_->GetVisible()) {
    line_start = icon_->bounds().right() + 8;
  }
  const bool show_clear =
      clear_button_ && clear_button_->GetVisible() &&
      (!clear_button_->layer() || clear_button_->layer()->opacity() > 0.0f);
  const int line_end =
      show_clear ? std::max(line_start, clear_button_->x() - 10) : width() - 2;
  if (line_end > line_start) {
    canvas->FillRect(
        gfx::Rect(line_start, height() / 2, line_end - line_start, 1),
        SkColorSetA(foreground, 0x22));
  }
}

bool RippleSpaceHeaderView::OnMousePressed(const ui::MouseEvent& event) {
  return false;
}

void RippleSpaceHeaderView::OnMouseEntered(const ui::MouseEvent& event) {
  if (!hovered_) {
    hovered_ = true;
    UpdateClearButtonState();
  }
}

void RippleSpaceHeaderView::OnMouseExited(const ui::MouseEvent& event) {
  if (hovered_) {
    hovered_ = false;
    UpdateClearButtonState();
  }
}

BEGIN_METADATA(RippleSpaceHeaderView)
END_METADATA

}  // namespace ripple
