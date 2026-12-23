// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_universal_search_view.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/case_conversion.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ripple/sidebar/ripple_folders_section_view.h"
#include "chrome/browser/ripple/sidebar/ripple_press_animation.h"
#include "chrome/browser/ripple/sidebar/ripple_space_controller.h"
#include "chrome/browser/ripple/sidebar/ripple_space_icons.h"
#include "chrome/browser/ripple/sidebar/ripple_theme_picker_view.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/tabs/split_tab_metrics.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/webui_url_constants.h"
#include "components/split_tabs/split_tab_visual_data.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/download/public/common/download_item.h"
#include "components/history/core/browser/history_service.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/favicon_status.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/base/cursor/cursor.h"
#include "ui/base/dragdrop/drag_drop_types.h"
#include "ui/base/dragdrop/os_exchange_data.h"
#include "ui/base/dragdrop/os_exchange_data_provider.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/image/image_skia_operations.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/text_elider.h"
#include "ui/gfx/vector_icon_types.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/widget/widget.h"
#include "url/url_util.h"

namespace ripple {

namespace {

constexpr int kPopoverWidth = 316;
constexpr int kMaxResultsHeight = 348;
constexpr int kSearchCardHeight = 36;
constexpr int kSearchHeaderHeight = 52;
constexpr int kBottomStripHeight = 42;
constexpr int kRowCornerRadius = 8;
constexpr float kCardCornerRadius = 10.0f;
constexpr int kIconSize = 16;
constexpr int kMediaGridCols = 3;

int ResultRowHeight() {
  return GetLayoutConstant(LayoutConstant::kVerticalTabHeight);
}

constexpr gfx::PathElement kSparklesPath[] = {
    gfx::CommandType::CANVAS_DIMENSIONS, 24,
    // Primary 4-point sparkle
    gfx::CommandType::MOVE_TO, 10, 2,
    gfx::CommandType::LINE_TO, 12.1f, 7.9f,
    gfx::CommandType::LINE_TO, 18, 10,
    gfx::CommandType::LINE_TO, 12.1f, 12.1f,
    gfx::CommandType::LINE_TO, 10, 18,
    gfx::CommandType::LINE_TO, 7.9f, 12.1f,
    gfx::CommandType::LINE_TO, 2, 10,
    gfx::CommandType::LINE_TO, 7.9f, 7.9f,
    gfx::CommandType::CLOSE,
    // Secondary small sparkle
    gfx::CommandType::MOVE_TO, 18.5f, 14,
    gfx::CommandType::LINE_TO, 19.6f, 16.9f,
    gfx::CommandType::LINE_TO, 22.5f, 18,
    gfx::CommandType::LINE_TO, 19.6f, 19.1f,
    gfx::CommandType::LINE_TO, 18.5f, 22,
    gfx::CommandType::LINE_TO, 17.4f, 19.1f,
    gfx::CommandType::LINE_TO, 14.5f, 18,
    gfx::CommandType::LINE_TO, 17.4f, 16.9f,
    gfx::CommandType::CLOSE,
};

constexpr gfx::VectorIconRep kSparklesReps[] = {{kSparklesPath}};
constexpr char kSparklesId[] = "ripple_sparkles";
constexpr gfx::VectorIcon kSparklesVectorIcon = {
    kSparklesReps, std::size(kSparklesReps), kSparklesId};

constexpr gfx::PathElement kMediaLibraryPath[] = {
    gfx::CommandType::CANVAS_DIMENSIONS, 24,
    gfx::CommandType::STROKE, 1.8f,
    gfx::CommandType::ROUND_RECT, 3, 4, 18, 16, 3.5f,
    gfx::CommandType::NEW_PATH,
    gfx::CommandType::STROKE, 1.6f,
    gfx::CommandType::CIRCLE, 8.5f, 9.5f, 1.4f,
    gfx::CommandType::NEW_PATH,
    gfx::CommandType::STROKE, 1.8f,
    gfx::CommandType::MOVE_TO, 3.5f, 17,
    gfx::CommandType::LINE_TO, 9, 12,
    gfx::CommandType::LINE_TO, 13.2f, 16,
    gfx::CommandType::LINE_TO, 16.5f, 13.2f,
    gfx::CommandType::LINE_TO, 20.5f, 17,
};

constexpr gfx::VectorIconRep kMediaLibraryReps[] = {{kMediaLibraryPath}};
constexpr char kMediaLibraryId[] = "ripple_media_library";
constexpr gfx::VectorIcon kMediaLibraryVectorIcon = {
    kMediaLibraryReps, std::size(kMediaLibraryReps), kMediaLibraryId};

bool MatchesQuery(const std::u16string& text, const std::u16string& lower_q) {
  if (lower_q.empty()) {
    return true;
  }
  return base::i18n::ToLower(text).find(lower_q) != std::u16string::npos;
}

class HairlineDivider : public views::View {
  METADATA_HEADER(HairlineDivider, views::View)

 public:
  HairlineDivider() { SetPreferredSize(gfx::Size(kPopoverWidth, 1)); }

  void OnPaint(gfx::Canvas* canvas) override {
    const auto* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
    gfx::Rect line = GetLocalBounds();
    line.Inset(gfx::Insets::VH(0, 12));
    canvas->FillRect(line, SkColorSetA(fg, 0x16));
  }
};

BEGIN_METADATA(HairlineDivider)
END_METADATA

class SearchInputCard : public views::View {
  METADATA_HEADER(SearchInputCard, views::View)

 public:
  SearchInputCard() = default;

  void OnPaint(gfx::Canvas* canvas) override {
    const auto* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
    const SkColor fill_color = SkColorSetA(fg, 0x0C);
    const SkColor stroke_color = SkColorSetA(fg, 0x1A);

    gfx::RectF r(GetLocalBounds());
    cc::PaintFlags fill;
    fill.setAntiAlias(true);
    fill.setStyle(cc::PaintFlags::kFill_Style);
    fill.setColor(fill_color);
    canvas->DrawPath(
        gfx::SquircleOrRRectPath(
            SkRRect::MakeRectXY(gfx::RectFToSkRect(r), kCardCornerRadius,
                                kCardCornerRadius)),
        fill);

    gfx::RectF stroke_r = r;
    stroke_r.Inset(0.5f);
    cc::PaintFlags stroke;
    stroke.setAntiAlias(true);
    stroke.setStyle(cc::PaintFlags::kStroke_Style);
    stroke.setStrokeWidth(1.0f);
    stroke.setColor(stroke_color);
    canvas->DrawPath(
        gfx::SquircleOrRRectPath(
            SkRRect::MakeRectXY(gfx::RectFToSkRect(stroke_r),
                                kCardCornerRadius - 0.5f,
                                kCardCornerRadius - 0.5f)),
        stroke);
    views::View::OnPaint(canvas);
  }
};

BEGIN_METADATA(SearchInputCard)
END_METADATA

class SectionHeaderView : public views::View {
  METADATA_HEADER(SectionHeaderView, views::View)

 public:
  SectionHeaderView(std::u16string title, bool is_first) {
    GetViewAccessibility().SetRole(ax::mojom::Role::kHeading);
    GetViewAccessibility().SetName(title);
    SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::TLBR(is_first ? 2 : 10, 12, 3, 12)));
    label_ = AddChildView(std::make_unique<views::Label>(std::move(title)));
    label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    label_->SetFontList(gfx::FontList().Derive(-2, gfx::Font::NORMAL,
                                               gfx::Font::Weight::MEDIUM));
    label_->SetAutoColorReadabilityEnabled(false);
    label_->SetSubpixelRenderingEnabled(false);
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    if (const auto* cp = GetColorProvider()) {
      label_->SetEnabledColor(SkColorSetA(
          cp->GetColor(kColorTabForegroundActiveFrameActive), 0x7A));
    }
  }

 private:
  raw_ptr<views::Label> label_ = nullptr;
};

BEGIN_METADATA(SectionHeaderView)
END_METADATA

class SearchResultRowButton : public views::Button {
  METADATA_HEADER(SearchResultRowButton, views::Button)

 public:
  SearchResultRowButton(std::u16string title,
                        std::u16string subtitle,
                        const gfx::ImageSkia& icon,
                        const gfx::VectorIcon* fallback_icon,
                        bool selected,
                        PressedCallback callback)
      : views::Button(std::move(callback)),
        custom_icon_(icon),
        fallback_icon_(fallback_icon),
        selected_(selected) {
    SetFocusBehavior(FocusBehavior::ACCESSIBLE_ONLY);
    SetPreferredSize(gfx::Size(kPopoverWidth - 16, ResultRowHeight()));
    GetViewAccessibility().SetRole(ax::mojom::Role::kListBoxOption);
    GetViewAccessibility().SetName(title);
    GetViewAccessibility().SetIsSelected(selected);
    if (!subtitle.empty()) {
      GetViewAccessibility().SetDescription(subtitle);
    }
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  kRowCornerRadius);

    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::TLBR(0, 10, 0, 10), 10));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    icon_view_ = AddChildView(std::make_unique<views::ImageView>());
    icon_view_->SetPreferredSize(gfx::Size(kIconSize, kIconSize));
    icon_view_->SetCanProcessEventsWithinSubtree(false);

    label_ = AddChildView(std::make_unique<views::Label>(std::move(title)));
    label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    label_->SetElideBehavior(gfx::ELIDE_TAIL);
    label_->SetAutoColorReadabilityEnabled(false);
    label_->SetSubpixelRenderingEnabled(false);
    label_->SetCanProcessEventsWithinSubtree(false);
    layout->SetFlexForView(label_, 1);

    if (!subtitle.empty()) {
      subtitle_label_ =
          AddChildView(std::make_unique<views::Label>(std::move(subtitle)));
      subtitle_label_->SetHorizontalAlignment(gfx::ALIGN_RIGHT);
      subtitle_label_->SetElideBehavior(gfx::ELIDE_TAIL);
      subtitle_label_->SetFontList(gfx::FontList().DeriveWithSizeDelta(-2));
      subtitle_label_->SetMaximumWidthSingleLine(84);
      subtitle_label_->SetAutoColorReadabilityEnabled(false);
      subtitle_label_->SetSubpixelRenderingEnabled(false);
      subtitle_label_->SetCanProcessEventsWithinSubtree(false);
    }
  }

  void SetSelected(bool selected) {
    if (selected_ == selected) {
      return;
    }
    selected_ = selected;
    GetViewAccessibility().SetIsSelected(selected);
    if (custom_icon_.isNull() && fallback_icon_) {
      if (const auto* cp = GetColorProvider()) {
        const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
        icon_view_->SetImage(ui::ImageModel::FromVectorIcon(
            *fallback_icon_, SkColorSetA(fg, selected_ ? 0xF0 : 0xC4),
            kIconSize));
      }
    }
    SchedulePaint();
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void OnMouseEntered(const ui::MouseEvent& event) override {
    views::Button::OnMouseEntered(event);
    SchedulePaint();
  }

  void OnMouseExited(const ui::MouseEvent& event) override {
    views::Button::OnMouseExited(event);
    SchedulePaint();
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (event.IsLeftMouseButton()) {
      ApplyZenPressScale(this, true, 0.985f);
    }
    return views::Button::OnMousePressed(event);
  }

  void OnMouseReleased(const ui::MouseEvent& event) override {
    ApplyZenPressScale(this, false);
    views::Button::OnMouseReleased(event);
  }

  void OnMouseCaptureLost() override {
    ApplyZenPressScale(this, false);
    views::Button::OnMouseCaptureLost();
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    const auto* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
    label_->SetEnabledColor(fg);
    if (subtitle_label_) {
      subtitle_label_->SetEnabledColor(SkColorSetA(fg, 0x62));
    }
    if (!custom_icon_.isNull()) {
      icon_view_->SetImage(ui::ImageModel::FromImageSkia(
          gfx::ImageSkiaOperations::CreateResizedImage(
              custom_icon_, skia::ImageOperations::RESIZE_BEST,
              gfx::Size(kIconSize, kIconSize))));
    } else if (fallback_icon_) {
      icon_view_->SetImage(ui::ImageModel::FromVectorIcon(
          *fallback_icon_, SkColorSetA(fg, selected_ ? 0xF0 : 0xC4),
          kIconSize));
    }
    SchedulePaint();
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const auto* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    if (selected_ || hovered) {
      const SkColor bg = cp->GetColor(kColorTabBackgroundActiveFrameActive);
      const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);

      // Adopt Ripple/Folders exact active & hover pill:
      // selected = full tab bg + 0x2E 1px stroke; hover = 0x6B tab bg + 0x1A stroke.
      cc::PaintFlags fill;
      fill.setAntiAlias(true);
      fill.setStyle(cc::PaintFlags::kFill_Style);
      fill.setColor(selected_ ? bg : SkColorSetA(bg, 0x6B));
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
              gfx::RectFToSkRect(gfx::RectF(GetLocalBounds())),
              kRowCornerRadius, kRowCornerRadius)),
          fill);

      cc::PaintFlags stroke;
      stroke.setAntiAlias(true);
      stroke.setStyle(cc::PaintFlags::kStroke_Style);
      stroke.setStrokeWidth(1.0f);
      stroke.setColor(SkColorSetA(fg, selected_ ? 0x2E : 0x1A));
      gfx::RectF stroke_rect(GetLocalBounds());
      stroke_rect.Inset(0.5f);
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
              gfx::RectFToSkRect(stroke_rect), kRowCornerRadius - 0.5f,
              kRowCornerRadius - 0.5f)),
          stroke);
    }
  }

 private:
  raw_ptr<views::ImageView> icon_view_ = nullptr;
  raw_ptr<views::Label> label_ = nullptr;
  raw_ptr<views::Label> subtitle_label_ = nullptr;
  gfx::ImageSkia custom_icon_;
  raw_ptr<const gfx::VectorIcon> fallback_icon_ = nullptr;
  bool selected_ = false;
};

BEGIN_METADATA(SearchResultRowButton)
END_METADATA

class FooterToolButton : public views::Button {
  METADATA_HEADER(FooterToolButton, views::Button)

 public:
  FooterToolButton(const gfx::VectorIcon& icon,
                   std::u16string tooltip,
                   PressedCallback callback)
      : views::Button(std::move(callback)), icon_(&icon) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(0, 32));
    SetTooltipText(tooltip);
    GetViewAccessibility().SetName(tooltip);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  kRowCornerRadius);

    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal));
    layout->set_main_axis_alignment(
        views::BoxLayout::MainAxisAlignment::kCenter);
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    icon_view_ = AddChildView(std::make_unique<views::ImageView>());
    icon_view_->SetPreferredSize(gfx::Size(kIconSize, kIconSize));
    icon_view_->SetCanProcessEventsWithinSubtree(false);
  }

  void SetActive(bool active) {
    if (active_ == active) {
      return;
    }
    active_ = active;
    UpdateIconColor();
    SchedulePaint();
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return ui::mojom::CursorType::kHand;
  }

  void OnMouseEntered(const ui::MouseEvent& event) override {
    views::Button::OnMouseEntered(event);
    UpdateIconColor();
    SchedulePaint();
  }

  void OnMouseExited(const ui::MouseEvent& event) override {
    views::Button::OnMouseExited(event);
    UpdateIconColor();
    SchedulePaint();
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (event.IsLeftMouseButton()) {
      ApplyZenPressScale(this, true, 0.96f);
    }
    return views::Button::OnMousePressed(event);
  }

  void OnMouseReleased(const ui::MouseEvent& event) override {
    ApplyZenPressScale(this, false);
    views::Button::OnMouseReleased(event);
  }

  void OnMouseCaptureLost() override {
    ApplyZenPressScale(this, false);
    views::Button::OnMouseCaptureLost();
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    UpdateIconColor();
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const auto* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    if (hovered || active_) {
      const SkColor bg = cp->GetColor(kColorTabBackgroundActiveFrameActive);
      const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
      const bool pressed = GetState() == STATE_PRESSED;

      cc::PaintFlags fill;
      fill.setAntiAlias(true);
      fill.setStyle(cc::PaintFlags::kFill_Style);
      fill.setColor(
          SkColorSetA(bg, pressed ? 0x99 : (active_ ? 0x85 : 0x6B)));
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
              gfx::RectFToSkRect(gfx::RectF(GetLocalBounds())),
              kRowCornerRadius, kRowCornerRadius)),
          fill);

      cc::PaintFlags stroke;
      stroke.setAntiAlias(true);
      stroke.setStyle(cc::PaintFlags::kStroke_Style);
      stroke.setStrokeWidth(1.0f);
      stroke.setColor(SkColorSetA(fg, active_ ? 0x2E : 0x1A));
      gfx::RectF stroke_rect(GetLocalBounds());
      stroke_rect.Inset(0.5f);
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
              gfx::RectFToSkRect(stroke_rect), kRowCornerRadius - 0.5f,
              kRowCornerRadius - 0.5f)),
          stroke);
    }
  }

 private:
  void UpdateIconColor() {
    const auto* cp = GetColorProvider();
    if (!cp || !icon_view_) {
      return;
    }
    const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    icon_view_->SetImage(ui::ImageModel::FromVectorIcon(
        *icon_, SkColorSetA(fg, (hovered || active_) ? 0xFF : 0xB8),
        kIconSize));
  }

  const raw_ptr<const gfx::VectorIcon> icon_;
  raw_ptr<views::ImageView> icon_view_ = nullptr;
  bool active_ = false;
};

BEGIN_METADATA(FooterToolButton)
END_METADATA

class MediaFilterChip : public views::Button {
  METADATA_HEADER(MediaFilterChip, views::Button)

 public:
  MediaFilterChip(std::u16string label, bool active, PressedCallback callback)
      : views::Button(std::move(callback)), active_(active) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    GetViewAccessibility().SetName(label);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), 7);
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::VH(4, 10), 0));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    label_ = AddChildView(std::make_unique<views::Label>(std::move(label)));
    label_->SetFontList(gfx::FontList().Derive(-2, gfx::Font::NORMAL,
                                               gfx::Font::Weight::MEDIUM));
    label_->SetAutoColorReadabilityEnabled(false);
    label_->SetSubpixelRenderingEnabled(false);
    label_->SetCanProcessEventsWithinSubtree(false);
  }

  ui::Cursor GetCursor(const ui::MouseEvent&) override {
    return ui::mojom::CursorType::kHand;
  }

  void OnMouseEntered(const ui::MouseEvent& event) override {
    views::Button::OnMouseEntered(event);
    SchedulePaint();
  }

  void OnMouseExited(const ui::MouseEvent& event) override {
    views::Button::OnMouseExited(event);
    SchedulePaint();
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    if (const auto* cp = GetColorProvider()) {
      const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
      label_->SetEnabledColor(SkColorSetA(fg, active_ ? 0xFF : 0xA8));
    }
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const auto* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    if (active_ || hovered) {
      const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
      cc::PaintFlags fill;
      fill.setAntiAlias(true);
      fill.setColor(SkColorSetA(fg, active_ ? 0x22 : 0x12));
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
              gfx::RectFToSkRect(gfx::RectF(GetLocalBounds())), 7, 7)),
          fill);
    }
  }

 private:
  raw_ptr<views::Label> label_ = nullptr;
  bool active_ = false;
};

BEGIN_METADATA(MediaFilterChip)
END_METADATA

class MediaThumbView : public views::View {
  METADATA_HEADER(MediaThumbView, views::View)

 public:
  MediaThumbView(gfx::Size size,
                 float radius,
                 bool aspect_fill,
                 bool accept_events = false)
      : size_(size), radius_(radius), aspect_fill_(aspect_fill) {
    SetPreferredSize(size_);
    SetCanProcessEventsWithinSubtree(accept_events);
  }

  void OnDragDone() override {
    if (layer()) {
      layer()->SetOpacity(1.0f);
    }
    views::View::OnDragDone();
  }

  void SetImage(const gfx::ImageSkia& image) {
    image_ = image;
    SchedulePaint();
  }

  base::WeakPtr<MediaThumbView> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }

  const gfx::ImageSkia& image() const { return image_; }

  void OnPaint(gfx::Canvas* canvas) override {
    const auto* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);

    gfx::RectF bounds(GetLocalBounds());
    SkPath clip_path = gfx::SquircleOrRRectPath(
        SkRRect::MakeRectXY(gfx::RectFToSkRect(bounds), radius_, radius_));

    canvas->Save();
    canvas->ClipPath(clip_path, true);

    cc::PaintFlags bg;
    bg.setAntiAlias(true);
    bg.setColor(SkColorSetA(fg, 0x10));
    canvas->DrawRect(GetLocalBounds(), bg);

    if (!image_.isNull() && image_.width() > 0 && image_.height() > 0) {
      const float iw = static_cast<float>(image_.width());
      const float ih = static_cast<float>(image_.height());
      const float bw = bounds.width();
      const float bh = bounds.height();
      const float scale =
          aspect_fill_ ? std::max(bw / iw, bh / ih) : std::min(bw / iw, bh / ih);
      const int dw = std::max(1, static_cast<int>(std::round(iw * scale)));
      const int dh = std::max(1, static_cast<int>(std::round(ih * scale)));
      const int dx = (GetLocalBounds().width() - dw) / 2;
      const int dy = (GetLocalBounds().height() - dh) / 2;
      canvas->DrawImageInt(image_, 0, 0, image_.width(), image_.height(), dx,
                           dy, dw, dh, /*filter=*/true);
    } else {
      const int icon_size = std::clamp(
          std::min(GetLocalBounds().width(), GetLocalBounds().height()) / 3,
          16, 36);
      const gfx::ImageSkia fallback = gfx::CreateVectorIcon(
          kMediaLibraryVectorIcon, icon_size, SkColorSetA(fg, 0x70));
      canvas->DrawImageInt(fallback,
                           (GetLocalBounds().width() - icon_size) / 2,
                           (GetLocalBounds().height() - icon_size) / 2);
    }
    canvas->Restore();
  }

 private:
  gfx::Size size_;
  float radius_;
  bool aspect_fill_;
  gfx::ImageSkia image_;
  base::WeakPtrFactory<MediaThumbView> weak_factory_{this};
};

BEGIN_METADATA(MediaThumbView)
END_METADATA

class MediaFileTileButton : public views::Button {
  METADATA_HEADER(MediaFileTileButton, views::Button)

 public:
  static constexpr int kTileWidth = 90;
  static constexpr int kTileHeight = 98;

  MediaFileTileButton(const MediaFileItem& item,
                      const gfx::ImageSkia& cached_thumb,
                      bool selected,
                      PressedCallback callback)
      : views::Button(std::move(callback)), selected_(selected) {
    SetFocusBehavior(FocusBehavior::ACCESSIBLE_ONLY);
    SetPreferredSize(gfx::Size(kTileWidth, kTileHeight));
    GetViewAccessibility().SetRole(ax::mojom::Role::kListBoxOption);
    GetViewAccessibility().SetName(item.name);
    GetViewAccessibility().SetIsSelected(selected);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  kCardCornerRadius);

    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical,
        gfx::Insets::TLBR(4, 4, 5, 4), 5));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);

    thumb_ = AddChildView(std::make_unique<MediaThumbView>(
        gfx::Size(kTileWidth - 8, 68), 9.0f, /*aspect_fill=*/true));
    if (!cached_thumb.isNull()) {
      thumb_->SetImage(cached_thumb);
    }

    title_ = AddChildView(std::make_unique<views::Label>(item.name));
    title_->SetHorizontalAlignment(gfx::ALIGN_CENTER);
    title_->SetElideBehavior(gfx::ELIDE_MIDDLE);
    title_->SetFontList(gfx::FontList().DeriveWithSizeDelta(-2).Derive(
        0, gfx::Font::NORMAL, gfx::Font::Weight::MEDIUM));
    title_->SetAutoColorReadabilityEnabled(false);
    title_->SetSubpixelRenderingEnabled(false);
    title_->SetCanProcessEventsWithinSubtree(false);
  }

  void SetSelected(bool selected) {
    if (selected_ == selected) {
      return;
    }
    selected_ = selected;
    GetViewAccessibility().SetIsSelected(selected);
    SchedulePaint();
  }

  void SetThumbnail(const gfx::ImageSkia& image) {
    if (thumb_ && !image.isNull()) {
      thumb_->SetImage(image);
    }
  }

  base::WeakPtr<MediaFileTileButton> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }

  ui::Cursor GetCursor(const ui::MouseEvent&) override {
    return ui::mojom::CursorType::kHand;
  }

  void OnMouseEntered(const ui::MouseEvent& event) override {
    views::Button::OnMouseEntered(event);
    SchedulePaint();
  }

  void OnMouseExited(const ui::MouseEvent& event) override {
    views::Button::OnMouseExited(event);
    SchedulePaint();
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (event.IsLeftMouseButton()) {
      ApplyZenPressScale(this, true, 0.965f);
    }
    return views::Button::OnMousePressed(event);
  }

  void OnMouseReleased(const ui::MouseEvent& event) override {
    ApplyZenPressScale(this, false);
    if (layer()) {
      layer()->SetOpacity(1.0f);
    }
    views::Button::OnMouseReleased(event);
  }

  void OnMouseCaptureLost() override {
    ApplyZenPressScale(this, false);
    if (layer()) {
      layer()->SetOpacity(1.0f);
    }
    views::Button::OnMouseCaptureLost();
  }

  void OnDragDone() override {
    ApplyZenPressScale(this, false);
    if (layer()) {
      layer()->SetOpacity(1.0f);
    }
    views::Button::OnDragDone();
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    if (const auto* cp = GetColorProvider()) {
      const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
      title_->SetEnabledColor(SkColorSetA(fg, 0xDF));
    }
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const auto* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    if (selected_ || hovered) {
      const SkColor bg = cp->GetColor(kColorTabBackgroundActiveFrameActive);
      const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
      const bool pressed = GetState() == STATE_PRESSED;
      cc::PaintFlags fill;
      fill.setAntiAlias(true);
      fill.setColor(
          SkColorSetA(bg, pressed ? 0x99 : (selected_ ? 0x7A : 0x52)));
      canvas->DrawPath(
          gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
              gfx::RectFToSkRect(gfx::RectF(GetLocalBounds())),
              kCardCornerRadius, kCardCornerRadius)),
          fill);
      if (selected_) {
        cc::PaintFlags stroke;
        stroke.setAntiAlias(true);
        stroke.setStyle(cc::PaintFlags::kStroke_Style);
        stroke.setStrokeWidth(1.0f);
        stroke.setColor(SkColorSetA(fg, 0x26));
        gfx::RectF sr(GetLocalBounds());
        sr.Inset(0.5f);
        canvas->DrawPath(
            gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
                gfx::RectFToSkRect(sr), kCardCornerRadius - 0.5f,
                kCardCornerRadius - 0.5f)),
            stroke);
      }
    }
  }

 private:
  raw_ptr<MediaThumbView> thumb_ = nullptr;
  raw_ptr<views::Label> title_ = nullptr;
  bool selected_ = false;
  base::WeakPtrFactory<MediaFileTileButton> weak_factory_{this};
};

BEGIN_METADATA(MediaFileTileButton)
END_METADATA

class MediaActionButton : public views::Button {
  METADATA_HEADER(MediaActionButton, views::Button)

 public:
  MediaActionButton(std::u16string text, PressedCallback callback)
      : views::Button(std::move(callback)) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(0, 32));
    GetViewAccessibility().SetName(text);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), 8);
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal, gfx::Insets::VH(0, 10), 0));
    layout->set_main_axis_alignment(
        views::BoxLayout::MainAxisAlignment::kCenter);
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    label_ = AddChildView(std::make_unique<views::Label>(std::move(text)));
    label_->SetFontList(gfx::FontList().Derive(-1, gfx::Font::NORMAL,
                                               gfx::Font::Weight::MEDIUM));
    label_->SetAutoColorReadabilityEnabled(false);
    label_->SetSubpixelRenderingEnabled(false);
    label_->SetCanProcessEventsWithinSubtree(false);
  }

  void SetText(std::u16string text) {
    if (label_) {
      label_->SetText(std::move(text));
    }
  }

  ui::Cursor GetCursor(const ui::MouseEvent&) override {
    return ui::mojom::CursorType::kHand;
  }

  void OnMouseEntered(const ui::MouseEvent& event) override {
    views::Button::OnMouseEntered(event);
    SchedulePaint();
  }

  void OnMouseExited(const ui::MouseEvent& event) override {
    views::Button::OnMouseExited(event);
    SchedulePaint();
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (event.IsLeftMouseButton()) {
      ApplyZenPressScale(this, true, 0.965f);
    }
    return views::Button::OnMousePressed(event);
  }

  void OnMouseReleased(const ui::MouseEvent& event) override {
    ApplyZenPressScale(this, false);
    views::Button::OnMouseReleased(event);
  }

  void OnMouseCaptureLost() override {
    ApplyZenPressScale(this, false);
    views::Button::OnMouseCaptureLost();
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    if (const auto* cp = GetColorProvider()) {
      label_->SetEnabledColor(cp->GetColor(kColorTabForegroundActiveFrameActive));
    }
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const auto* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    const bool pressed = GetState() == STATE_PRESSED;
    const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
    cc::PaintFlags fill;
    fill.setAntiAlias(true);
    fill.setColor(SkColorSetA(fg, pressed ? 0x2A : (hovered ? 0x1E : 0x12)));
    canvas->DrawPath(
        gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
            gfx::RectFToSkRect(gfx::RectF(GetLocalBounds())), 8, 8)),
        fill);
  }

 private:
  raw_ptr<views::Label> label_ = nullptr;
};

BEGIN_METADATA(MediaActionButton)
END_METADATA

class SearchResultsContainerView : public views::View {
  METADATA_HEADER(SearchResultsContainerView, views::View)

 public:
  void ClearTrackedItems() {
    result_rows.clear();
    media_tiles.clear();
  }

  std::vector<raw_ptr<SearchResultRowButton>> result_rows;
  std::vector<raw_ptr<MediaFileTileButton>> media_tiles;
};

BEGIN_METADATA(SearchResultsContainerView)
END_METADATA

}  // namespace

RippleUniversalSearchView::RippleUniversalSearchView(
    BrowserWindowInterface* browser,
    RippleSpaceController* space_controller,
    views::View* anchor)
    : browser_(browser ? browser->GetWeakPtr() : nullptr),
      space_controller_(
          space_controller ? space_controller->GetWeakPtr() : nullptr),
      anchor_tracker_(anchor) {
  auto* root_layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical, gfx::Insets(), 0));
  root_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);

  // Arc-style search input card
  auto* search_header = AddChildView(std::make_unique<views::View>());
  search_header->SetPreferredSize(gfx::Size(kPopoverWidth, kSearchHeaderHeight));
  auto* search_header_layout =
      search_header->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kVertical,
          gfx::Insets::TLBR(10, 10, 6, 10), 0));
  search_header_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);

  auto* search_card =
      search_header->AddChildView(std::make_unique<SearchInputCard>());
  search_card->SetPreferredSize(
      gfx::Size(kPopoverWidth - 20, kSearchCardHeight));
  auto* search_row_layout =
      search_card->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal,
          gfx::Insets::TLBR(0, 11, 0, 7), 8));
  search_row_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);

  search_icon_ =
      search_card->AddChildView(std::make_unique<views::ImageView>());

  search_field_ =
      search_card->AddChildView(std::make_unique<views::Textfield>());
  search_field_->SetBorder(views::CreateEmptyBorder(gfx::Insets()));
  search_field_->SetBackgroundEnabled(false);
  search_field_->SetTextColorId(kColorTabForegroundActiveFrameActive);
  search_field_->SetFontList(gfx::FontList().DeriveWithSizeDelta(1));
  views::FocusRing::Remove(search_field_);
  search_field_->SetPlaceholderText(
      u"Search tabs, bookmarks, or create…");
  search_field_->SetController(this);
  search_row_layout->SetFlexForView(search_field_, 1);

  clear_button_ =
      search_card->AddChildView(views::CreateVectorImageButtonWithNativeTheme(
          base::BindRepeating(&RippleUniversalSearchView::ClearSearch,
                              base::Unretained(this)),
          vector_icons::kCloseIcon, 12, kColorToolbarButtonIcon,
          kColorToolbarButtonIconInactive, kColorToolbarButtonIcon));
  clear_button_->SetPreferredSize(gfx::Size(24, 24));
  clear_button_->SetVisible(false);
  clear_button_->SetTooltipText(u"Clear search");
  views::InstallRoundRectHighlightPathGenerator(clear_button_, gfx::Insets(),
                                                6);

  // Scrollable results area
  scroll_view_ = AddChildView(std::make_unique<views::ScrollView>());
  scroll_view_->SetBackgroundColor(std::nullopt);
  scroll_view_->SetDrawOverflowIndicator(false);
  scroll_view_->ClipHeightTo(0, kMaxResultsHeight);
  scroll_view_->SetHorizontalScrollBarMode(
      views::ScrollView::ScrollBarMode::kDisabled);
  root_layout->SetFlexForView(scroll_view_, 1);

  auto results = std::make_unique<SearchResultsContainerView>();
  results->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical, gfx::Insets::TLBR(2, 8, 8, 8),
      2));
  results_container_ = scroll_view_->SetContents(std::move(results));
  results_container_->GetViewAccessibility().SetRole(ax::mojom::Role::kListBox);

  AddChildView(std::make_unique<HairlineDivider>());

  // Perpetual bottom utility strip: History, Downloads, Media, Screenshot,
  // Theme, Settings
  auto* bottom_strip = AddChildView(std::make_unique<views::View>());
  bottom_strip->SetPreferredSize(gfx::Size(kPopoverWidth, kBottomStripHeight));
  auto* strip_layout =
      bottom_strip->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal,
          gfx::Insets::VH(5, 10), 4));
  strip_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);

  auto add_strip_btn = [&](const gfx::VectorIcon& icon,
                           std::u16string tooltip,
                           base::RepeatingClosure cb) -> FooterToolButton* {
    auto* btn = bottom_strip->AddChildView(
        std::make_unique<FooterToolButton>(icon, std::move(tooltip),
                                           std::move(cb)));
    strip_layout->SetFlexForView(btn, 1);
    return btn;
  };

  add_strip_btn(
      kHistoryIcon, u"History (⌘Y)",
      base::BindRepeating(
          [](RippleUniversalSearchView* self) {
            base::WeakPtr<BrowserWindowInterface> b = self->browser_;
            if (self->GetWidget()) self->GetWidget()->Close();
            if (b) chrome::ShowHistory(b.get());
          },
          base::Unretained(this)));

  add_strip_btn(
      kDownloadIcon, u"Downloads (⌘⇧J)",
      base::BindRepeating(
          [](RippleUniversalSearchView* self) {
            base::WeakPtr<BrowserWindowInterface> b = self->browser_;
            if (self->GetWidget()) self->GetWidget()->Close();
            if (b) chrome::ShowDownloads(b.get());
          },
          base::Unretained(this)));

  media_button_ = add_strip_btn(
      kMediaLibraryVectorIcon, u"Media & Files",
      base::BindRepeating(&RippleUniversalSearchView::ToggleMediaMode,
                          base::Unretained(this)));

  add_strip_btn(
      kScreenshotRegionIcon, u"Capture Screenshot",
      base::BindRepeating(
          [](RippleUniversalSearchView* self) {
            base::WeakPtr<BrowserWindowInterface> b = self->browser_;
            if (self->GetWidget()) self->GetWidget()->Close();
            if (b) chrome::ScreenshotCapture(b.get());
          },
          base::Unretained(this)));

  add_strip_btn(
      *GetSpaceIcon("palette").icon, u"Space Theme",
      base::BindRepeating(
          [](RippleUniversalSearchView* self) {
            base::WeakPtr<BrowserWindowInterface> b = self->browser_;
            views::View* anchor = self->anchor_tracker_.view();
            base::WeakPtr<RippleSpaceController> ctrl = self->space_controller_;
            if (self->GetWidget()) self->GetWidget()->Close();
            if (!b || !anchor || !ctrl) return;
            const Space active = ctrl->GetActiveSpace();
            ShowThemePickerPopover(
                anchor, b.get(), active.color,
                base::BindRepeating(
                    [](base::WeakPtr<RippleSpaceController> c,
                       std::string space_id, std::optional<SkColor> color) {
                      if (c) c->SetSpaceColor(space_id, color);
                    },
                    ctrl, active.id));
          },
          base::Unretained(this)));

  add_strip_btn(
      vector_icons::kSettingsIcon, u"Settings (⌘,)",
      base::BindRepeating(
          [](RippleUniversalSearchView* self) {
            base::WeakPtr<BrowserWindowInterface> b = self->browser_;
            if (self->GetWidget()) self->GetWidget()->Close();
            if (b) chrome::ShowSettings(b.get());
          },
          base::Unretained(this)));

  RunQuery(std::u16string());
}

RippleUniversalSearchView::~RippleUniversalSearchView() = default;

views::View* RippleUniversalSearchView::GetFocusView() {
  return search_field_;
}

gfx::Size RippleUniversalSearchView::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  const int natural_h = results_container_->GetPreferredSize().height();
  const int min_h =
      (!current_query_.empty() && !preview_item_) ? kMaxResultsHeight : 0;
  const int results_h = std::clamp(natural_h, min_h, kMaxResultsHeight);
  return gfx::Size(kPopoverWidth,
                   kSearchHeaderHeight + results_h + 1 + kBottomStripHeight);
}

void RippleUniversalSearchView::OnThemeChanged() {
  views::View::OnThemeChanged();
  const auto* cp = GetColorProvider();
  if (!cp) {
    return;
  }
  const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
  if (search_icon_) {
    search_icon_->SetImage(ui::ImageModel::FromVectorIcon(
        vector_icons::kSearchIcon, SkColorSetA(fg, 0x99), 15));
  }
  if (bubble_delegate_) {
    const SkColor toolbar = cp->GetColor(kColorToolbar);
    const SkColor frame = cp->GetColor(ui::kColorFrameActive);
    bubble_delegate_->SetBackgroundColor(
        color_utils::AlphaBlend(toolbar, frame, 0.72f));
  }
}

void RippleUniversalSearchView::ContentsChanged(
    views::Textfield* sender,
    const std::u16string& new_contents) {
  clear_button_->SetVisible(!new_contents.empty());
  if (mode_ == Mode::kMedia) {
    preview_item_.reset();
    selected_index_ = new_contents.empty() ? -1 : 0;
    RunQuery(new_contents);
    return;
  }
  selected_index_ = -1;
  RunQuery(new_contents);
}

bool RippleUniversalSearchView::HandleKeyEvent(views::Textfield* sender,
                                               const ui::KeyEvent& key_event) {
  if (key_event.type() != ui::EventType::kKeyPressed) {
    return false;
  }
  if (key_event.key_code() == ui::VKEY_TAB) {
    if (auto* fm = GetFocusManager()) {
      fm->AdvanceFocus(/*reverse=*/key_event.IsShiftDown());
      return true;
    }
  }
  if (mode_ == Mode::kMedia) {
    if (key_event.key_code() == ui::VKEY_ESCAPE) {
      if (preview_item_) {
        CloseMediaPreview();
        return true;
      }
      if (GetWidget()) {
        GetWidget()->Close();
      }
      return true;
    }
    if (!preview_item_ && key_event.key_code() == ui::VKEY_DOWN) {
      MoveSelection(kMediaGridCols);
      return true;
    }
    if (!preview_item_ && key_event.key_code() == ui::VKEY_UP) {
      MoveSelection(-kMediaGridCols);
      return true;
    }
    if (!preview_item_ && key_event.key_code() == ui::VKEY_RIGHT) {
      MoveSelection(1);
      return true;
    }
    if (!preview_item_ && key_event.key_code() == ui::VKEY_LEFT) {
      MoveSelection(-1);
      return true;
    }
    if (key_event.key_code() == ui::VKEY_RETURN) {
      if (preview_item_) {
        OpenMediaFile(preview_item_->path);
        return true;
      }
      if (selected_index_ >= 0 &&
          selected_index_ < static_cast<int>(media_filtered_items_.size())) {
        OpenMediaPreview(media_filtered_items_[selected_index_]);
      }
      return true;
    }
    return false;
  }
  if (key_event.key_code() == ui::VKEY_DOWN) {
    MoveSelection(1);
    return true;
  }
  if (key_event.key_code() == ui::VKEY_UP) {
    MoveSelection(-1);
    return true;
  }
  if (key_event.key_code() == ui::VKEY_RETURN) {
    if (selected_index_ >= 0 &&
        selected_index_ < static_cast<int>(flat_items_.size())) {
      ActivateItem(flat_items_[selected_index_]);
    } else if (!current_query_.empty()) {
      SearchItem ask;
      ask.kind = SearchItem::Kind::kAskAi;
      ask.title = current_query_;
      ActivateItem(ask);
    }
    return true;
  }
  if (key_event.key_code() == ui::VKEY_ESCAPE) {
    if (GetWidget()) {
      GetWidget()->Close();
    }
    return true;
  }
  return false;
}

void RippleUniversalSearchView::WriteDragDataForView(
    views::View* sender,
    const gfx::Point& press_pt,
    ui::OSExchangeData* data) {
  auto it = drag_sources_.find(sender);
  if (it == drag_sources_.end() || !data) {
    return;
  }
  const MediaFileItem& item = it->second;
  data->SetFilename(item.path);

  // Build a crisp floating squircle drag card with thumbnail + filename.
  const auto* cp = GetColorProvider();
  if (!cp) {
    return;
  }
  constexpr int kDragW = 196;
  constexpr int kDragH = 40;
  gfx::Canvas canvas(gfx::Size(kDragW, kDragH), 2.0f, /*is_opaque=*/false);
  const SkColor card_bg =
      SkColorSetA(cp->GetColor(ui::kColorBubbleBackground), 0xF0);
  const SkColor text_fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
  const SkColor card_border = SkColorSetA(text_fg, 0x26);

  cc::PaintFlags fill;
  fill.setAntiAlias(true);
  fill.setColor(card_bg);
  canvas.DrawPath(
      gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
          SkRect::MakeWH(kDragW, kDragH), 10, 10)),
      fill);

  cc::PaintFlags stroke;
  stroke.setAntiAlias(true);
  stroke.setStyle(cc::PaintFlags::kStroke_Style);
  stroke.setStrokeWidth(1.0f);
  stroke.setColor(card_border);
  canvas.DrawPath(
      gfx::SquircleOrRRectPath(SkRRect::MakeRectXY(
          SkRect::MakeLTRB(0.5f, 0.5f, kDragW - 0.5f, kDragH - 0.5f), 9.5f,
          9.5f)),
      stroke);

  auto thumb_it = loaded_thumbs_.find(item.path.AsUTF8Unsafe());
  if (thumb_it != loaded_thumbs_.end() && !thumb_it->second.isNull()) {
    const gfx::ImageSkia& img = thumb_it->second;
    canvas.Save();
    canvas.ClipPath(
        gfx::SquircleOrRRectPath(
            SkRRect::MakeRectXY(SkRect::MakeXYWH(7, 6, 28, 28), 6, 6)),
        true);
    canvas.DrawImageInt(img, 0, 0, img.width(), img.height(), 7, 6, 28, 28,
                        true);
    canvas.Restore();
  } else {
    const gfx::ImageSkia fallback =
        gfx::CreateVectorIcon(kMediaLibraryVectorIcon, 18, text_fg);
    canvas.DrawImageInt(fallback, 12, 11);
  }

  const gfx::FontList font =
      gfx::FontList().Derive(-1, gfx::Font::NORMAL, gfx::Font::Weight::MEDIUM);
  const std::u16string elided = gfx::ElideText(
      item.name, font, kDragW - 52, gfx::ELIDE_MIDDLE);
  canvas.DrawStringRect(elided, font, text_fg,
                        gfx::Rect(42, 0, kDragW - 50, kDragH));

  data->provider().SetDragImage(
      gfx::ImageSkia::CreateFromBitmap(canvas.GetBitmap(),
                                       canvas.image_scale()),
      gfx::Vector2d(24, 20));
}

int RippleUniversalSearchView::GetDragOperationsForView(views::View* sender,
                                                        const gfx::Point& p) {
  return drag_sources_.contains(sender) ? ui::DragDropTypes::DRAG_COPY
                                        : ui::DragDropTypes::DRAG_NONE;
}

bool RippleUniversalSearchView::CanStartDragForView(views::View* sender,
                                                    const gfx::Point& press_pt,
                                                    const gfx::Point& p) {
  return drag_sources_.contains(sender);
}

void RippleUniversalSearchView::OnWillStartDragForView(
    views::View* dragged_view) {
  if (dragged_view) {
    dragged_view->SetPaintToLayer();
    dragged_view->layer()->SetFillsBoundsOpaquely(false);
    dragged_view->layer()->SetOpacity(0.45f);
  }
}

void RippleUniversalSearchView::SetMode(Mode mode) {
  if (mode_ == mode) {
    return;
  }
  mode_ = mode;
  preview_item_.reset();
  selected_index_ = -1;
  if (media_button_) {
    static_cast<FooterToolButton*>(media_button_.get())
        ->SetActive(mode_ == Mode::kMedia);
  }
  if (search_field_) {
    search_field_->SetPlaceholderText(
        mode_ == Mode::kMedia ? u"Search files, screenshots, downloads…"
                              : u"Search tabs, bookmarks, or create…");
    search_field_->SetText(std::u16string());
    search_field_->RequestFocus();
  }
  if (clear_button_) {
    clear_button_->SetVisible(false);
  }
  current_query_.clear();
  if (mode_ == Mode::kMedia) {
    media_loading_ = media_all_items_.empty();
    RebuildResults();
    QueryMediaLibrary(
        /*force_refresh=*/false,
        base::BindOnce(&RippleUniversalSearchView::OnMediaIndexed,
                       weak_factory_.GetWeakPtr()));
  } else {
    RunQuery(std::u16string());
  }
}

void RippleUniversalSearchView::ToggleMediaMode() {
  SetMode(mode_ == Mode::kMedia ? Mode::kSearch : Mode::kMedia);
}

void RippleUniversalSearchView::SetMediaCategory(MediaCategory category) {
  if (media_category_ == category) {
    return;
  }
  media_category_ = category;
  preview_item_.reset();
  selected_index_ = current_query_.empty() ? -1 : 0;
  RunQuery(current_query_);
  if (search_field_) {
    search_field_->RequestFocus();
  }
}

void RippleUniversalSearchView::OpenMediaPreview(const MediaFileItem& item) {
  preview_item_ = item;
  RebuildResults();
}

void RippleUniversalSearchView::CloseMediaPreview() {
  preview_item_.reset();
  RebuildResults();
  if (search_field_) {
    search_field_->RequestFocus();
  }
}

void RippleUniversalSearchView::OnMediaIndexed(
    std::vector<MediaFileItem> items) {
  media_loading_ = false;
  media_all_items_ = std::move(items);
  if (mode_ == Mode::kMedia) {
    RunQuery(current_query_);
  }
}

void RippleUniversalSearchView::RunQuery(const std::u16string& query) {
  current_query_ = query;
  if (mode_ == Mode::kMedia) {
    media_filtered_items_ =
        FilterMediaItems(media_all_items_, media_category_, query);
    RebuildResults();
    return;
  }
  const std::u16string lower_q = base::i18n::ToLower(query);

  action_items_.clear();
  tab_items_.clear();
  bookmark_items_.clear();
  history_items_.clear();
  download_items_.clear();
  setting_items_.clear();

  // 0. Create Actions
  if (MatchesQuery(u"New Folder create", lower_q)) {
    SearchItem item;
    item.kind = SearchItem::Kind::kNewFolder;
    item.title = u"New Folder";
    action_items_.push_back(std::move(item));
  }
  if (MatchesQuery(u"New Space create", lower_q)) {
    SearchItem item;
    item.kind = SearchItem::Kind::kNewSpace;
    item.title = u"New Space…";
    action_items_.push_back(std::move(item));
  }
  if (MatchesQuery(u"New Split Tab split view create", lower_q)) {
    SearchItem item;
    item.kind = SearchItem::Kind::kNewSplitTab;
    item.title = u"New Split Tab";
    action_items_.push_back(std::move(item));
  }

  if (!browser_) {
    RebuildResults();
    return;
  }

  // 1. Open Tabs
  if (TabStripModel* model = browser_->GetTabStripModel()) {
    for (int i = 0; i < model->count(); ++i) {
      tabs::TabInterface* tab = model->GetTabAtIndex(i);
      content::WebContents* wc = tab ? tab->GetContents() : nullptr;
      if (!wc) {
        continue;
      }
      const std::u16string title = wc->GetTitle();
      const GURL& url = wc->GetVisibleURL();
      const std::u16string url_str = base::UTF8ToUTF16(url.spec());
      if (MatchesQuery(title, lower_q) || MatchesQuery(url_str, lower_q)) {
        SearchItem item;
        item.kind = SearchItem::Kind::kOpenTab;
        item.title = title.empty() ? url_str : title;
        item.url = url;
        item.tab_handle = tab->GetHandle();
        if (auto* entry = wc->GetController().GetVisibleEntry();
            entry && !entry->GetFavicon().image.IsEmpty()) {
          item.icon = entry->GetFavicon().image.AsImageSkia();
        }
        tab_items_.push_back(std::move(item));
        if (tab_items_.size() >= 6) {
          break;
        }
      }
    }
  }

  Profile* profile = browser_->GetProfile();
  if (!profile) {
    RebuildResults();
    return;
  }

  // 2. Bookmarks
  if (!query.empty()) {
    if (auto* bm_model =
            BookmarkModelFactory::GetForBrowserContext(profile)) {
      std::vector<const bookmarks::BookmarkNode*> stack;
      if (bm_model->root_node()) {
        stack.push_back(bm_model->root_node());
      }
      while (!stack.empty() && bookmark_items_.size() < 5) {
        const bookmarks::BookmarkNode* node = stack.back();
        stack.pop_back();
        if (node->is_url()) {
          const std::u16string& title = node->GetTitle();
          const std::u16string url_str = base::UTF8ToUTF16(node->url().spec());
          if (MatchesQuery(title, lower_q) || MatchesQuery(url_str, lower_q)) {
            SearchItem item;
            item.kind = SearchItem::Kind::kBookmark;
            item.title = title.empty() ? url_str : title;
            item.url = node->url();
            bookmark_items_.push_back(std::move(item));
          }
        } else {
          for (auto it = node->children().rbegin();
               it != node->children().rend(); ++it) {
            stack.push_back(it->get());
          }
        }
      }
    }
  }

  // 3. Downloads
  if (auto* dm = profile->GetDownloadManager()) {
    content::DownloadManager::DownloadVector downloads;
    dm->GetAllDownloads(&downloads);
    for (auto it = downloads.rbegin(); it != downloads.rend(); ++it) {
      download::DownloadItem* dl = *it;
      if (!dl) {
        continue;
      }
      const std::u16string name =
          dl->GetTargetFilePath().BaseName().LossyDisplayName();
      if (MatchesQuery(name, lower_q)) {
        SearchItem item;
        item.kind = SearchItem::Kind::kDownload;
        item.title = name;
        item.url = dl->GetURL();
        item.download_guid = dl->GetGuid();
        download_items_.push_back(std::move(item));
        if (download_items_.size() >= 4) {
          break;
        }
      }
    }
  }

  // 4. Settings pages & options
  if (!query.empty()) {
    struct SettingsEntry {
      const char16_t* title;
      const char16_t* subtitle;
      const char* subpage;
      const char16_t* keywords;
    };
    static constexpr SettingsEntry kSettingsEntries[] = {
        {u"Appearance & Behavior", u"Settings", chrome::kAppearanceSubPage,
         u"appearance behavior theme layout vertical sidebar density zoom "
         u"translucent vibrancy toolbar rounded frame"},
        {u"Behavior & Tab Options", u"Appearance", chrome::kAppearanceSubPage,
         u"new tab next to active mru tab cycling split view drag drop "
         u"persistent pins shift right click"},
        {u"Customize Fonts", u"Appearance", chrome::kFontsSubPage,
         u"fonts serif sans monospace font size"},
        {u"Privacy & Security", u"Settings", chrome::kPrivacySubPage,
         u"privacy security tracking third party cookies do not track"},
        {u"Clear Browsing Data", u"Privacy", chrome::kClearBrowserDataSubPage,
         u"clear browsing data history cache cookies passwords delete"},
        {u"Cookies & Site Data", u"Privacy", chrome::kCookieSettingsSubPage,
         u"cookies third party site data"},
        {u"Site Settings", u"Privacy", chrome::kContentSettingsSubPage,
         u"site settings permissions camera microphone location javascript "
         u"notifications popups ads"},
        {u"Security & Certificates", u"Privacy", chrome::kSecuritySubPage,
         u"security https dns certificates safe browsing"},
        {u"Fingerprinting Noise", u"Privacy", chrome::kNoiseSubPage,
         u"noise fingerprinting canvas audio hardware concurrency privacy"},
        {u"Ripple Services", u"Privacy", "privacy/services",
         u"ripple services bangs proxy extensions"},
        {u"Performance & Memory", u"Settings", chrome::kPerformanceSubPage,
         u"performance memory saver battery power preloading"},
        {u"Search Engine", u"Settings", chrome::kSearchSubPage,
         u"search engine default omnibox suggestions"},
        {u"Manage Search Engines", u"Search", chrome::kSearchEnginesSubPage,
         u"search engines site search shortcuts"},
        {u"Default Browser", u"Settings", chrome::kDefaultBrowserSubPage,
         u"default browser make default"},
        {u"On Startup", u"Settings", chrome::kOnStartupSubPage,
         u"on startup continue where you left off new tab page"},
        {u"Languages", u"Settings", chrome::kLanguageOptionsSubPage,
         u"languages spell check translate"},
        {u"Downloads", u"Settings", chrome::kDownloadsSubPage,
         u"downloads location ask where to save"},
        {u"Accessibility", u"Settings", chrome::kAccessibilitySubPage,
         u"accessibility live caption focus highlight"},
        {u"System", u"Settings", "system",
         u"system proxy hardware graphics acceleration background apps"},
        {u"Keyboard Shortcuts", u"System", "system/shortcuts",
         u"keyboard shortcuts keybindings hotkeys"},
        {u"Reset Settings", u"Settings", chrome::kResetSubPage,
         u"reset settings restore defaults"},
        {u"About Ripple", u"Settings", chrome::kHelpSubPage,
         u"about ripple version updates"},
    };
    for (const SettingsEntry& entry : kSettingsEntries) {
      if (MatchesQuery(entry.title, lower_q) ||
          MatchesQuery(entry.keywords, lower_q)) {
        SearchItem item;
        item.kind = SearchItem::Kind::kSettings;
        item.title = entry.title;
        item.subtitle = entry.subtitle;
        item.settings_subpage = entry.subpage;
        setting_items_.push_back(std::move(item));
        if (setting_items_.size() >= 5) {
          break;
        }
      }
    }
  }

  // 5. History (async)
  history_task_tracker_.TryCancelAll();
  if (auto* history_service = HistoryServiceFactory::GetForProfile(
          profile, ServiceAccessType::EXPLICIT_ACCESS)) {
    history::QueryOptions options;
    options.max_count = 8;
    options.duplicate_policy = history::QueryOptions::REMOVE_ALL_DUPLICATES;
    history_service->QueryHistory(
        query, options,
        base::BindOnce(&RippleUniversalSearchView::OnHistoryResults,
                       weak_factory_.GetWeakPtr(), query),
        &history_task_tracker_);
  }

  RebuildResults();
}

void RippleUniversalSearchView::OnHistoryResults(
    const std::u16string& query,
    history::QueryResults results) {
  if (query != current_query_) {
    return;
  }
  std::optional<SearchItem> prev_selected;
  if (selected_index_ >= 0 &&
      selected_index_ < static_cast<int>(flat_items_.size())) {
    if (!(selected_index_ == 0 && flat_items_.size() == 1 &&
          flat_items_[0].kind == SearchItem::Kind::kAskAi)) {
      prev_selected = flat_items_[selected_index_];
    } else {
      selected_index_ = -1;
    }
  }
  history_items_.clear();
  for (const auto& r : results) {
    SearchItem item;
    item.kind = SearchItem::Kind::kHistory;
    item.title = r.title().empty() ? base::UTF8ToUTF16(r.url().spec())
                                   : r.title();
    item.url = r.url();
    history_items_.push_back(std::move(item));
    if (history_items_.size() >= 8) {
      break;
    }
  }
  RebuildResults(std::move(prev_selected));
}

void RippleUniversalSearchView::RebuildResults(
    std::optional<SearchItem> preserve_selection) {
  auto* container =
      static_cast<SearchResultsContainerView*>(results_container_.get());
  container->ClearTrackedItems();
  drag_sources_.clear();
  results_container_->RemoveAllChildViews();
  flat_items_.clear();

  if (mode_ == Mode::kMedia) {
    if (preview_item_) {
      RebuildMediaPreview();
    } else {
      RebuildMediaResults();
    }
    return;
  }

  struct Section {
    std::u16string title;
    std::vector<const gfx::VectorIcon*> icons;
  };
  std::vector<Section> sections;

  auto append_section = [&](std::u16string title,
                            std::vector<SearchItem> items,
                            std::vector<const gfx::VectorIcon*> icons) {
    if (items.empty()) {
      return;
    }
    Section section;
    section.title = std::move(title);
    section.icons = std::move(icons);
    for (auto& item : items) {
      flat_items_.push_back(std::move(item));
    }
    sections.push_back(std::move(section));
  };

  // Ask AI directly when query is non-empty
  if (!current_query_.empty()) {
    SearchItem ask;
    ask.kind = SearchItem::Kind::kAskAi;
    ask.title = u"Ask AI: " + current_query_;
    append_section(u"Ask AI", {std::move(ask)}, {&GetSparklesIcon()});
  }

  if (!action_items_.empty()) {
    std::vector<const gfx::VectorIcon*> icons;
    icons.reserve(action_items_.size());
    for (const auto& item : action_items_) {
      const gfx::VectorIcon* icon = &kAddIcon;
      if (item.kind == SearchItem::Kind::kNewFolder) {
        icon = &GetFolderIcon();
      } else if (item.kind == SearchItem::Kind::kNewSplitTab) {
        icon = &kSplitSceneIcon;
      }
      icons.push_back(icon);
    }
    append_section(u"Create", action_items_, std::move(icons));
  }

  append_section(
      u"Open Tabs", tab_items_,
      std::vector<const gfx::VectorIcon*>(tab_items_.size(),
                                          &vector_icons::kGlobeIcon));
  append_section(
      u"Bookmarks", bookmark_items_,
      std::vector<const gfx::VectorIcon*>(bookmark_items_.size(),
                                          &vector_icons::kGlobeIcon));
  append_section(
      u"History", history_items_,
      std::vector<const gfx::VectorIcon*>(history_items_.size(),
                                          &kHistoryIcon));
  append_section(
      u"Downloads", download_items_,
      std::vector<const gfx::VectorIcon*>(download_items_.size(),
                                          &kDownloadIcon));
  append_section(
      u"Settings", setting_items_,
      std::vector<const gfx::VectorIcon*>(setting_items_.size(),
                                          &vector_icons::kSettingsIcon));

  auto is_same_item = [](const SearchItem& a, const SearchItem& b) {
    if (a.kind != b.kind) {
      return false;
    }
    switch (a.kind) {
      case SearchItem::Kind::kAskAi:
      case SearchItem::Kind::kNewFolder:
      case SearchItem::Kind::kNewSpace:
      case SearchItem::Kind::kNewSplitTab:
        return true;
      case SearchItem::Kind::kOpenTab:
        return a.tab_handle == b.tab_handle;
      case SearchItem::Kind::kBookmark:
      case SearchItem::Kind::kHistory:
        return a.url == b.url;
      case SearchItem::Kind::kDownload:
        return a.download_guid == b.download_guid;
      case SearchItem::Kind::kSettings:
        return a.settings_subpage == b.settings_subpage;
    }
  };

  auto default_search_selection = [&]() -> int {
    if (flat_items_.empty()) {
      return -1;
    }
    for (size_t i = 0; i < flat_items_.size(); ++i) {
      if (flat_items_[i].kind != SearchItem::Kind::kAskAi) {
        return static_cast<int>(i);
      }
    }
    return 0;
  };

  if (preserve_selection) {
    bool found = false;
    for (size_t i = 0; i < flat_items_.size(); ++i) {
      if (is_same_item(flat_items_[i], *preserve_selection)) {
        selected_index_ = static_cast<int>(i);
        found = true;
        break;
      }
    }
    if (!found && selected_index_ >= static_cast<int>(flat_items_.size())) {
      selected_index_ = current_query_.empty()
                            ? (flat_items_.empty() ? -1 : 0)
                            : default_search_selection();
    }
  } else if (!current_query_.empty() &&
             (selected_index_ < 0 ||
              selected_index_ >= static_cast<int>(flat_items_.size()))) {
    selected_index_ = default_search_selection();
  } else if (selected_index_ >= static_cast<int>(flat_items_.size())) {
    selected_index_ = flat_items_.empty() ? -1 : 0;
  }

  int flat_idx = 0;
  for (size_t s = 0; s < sections.size(); ++s) {
    results_container_->AddChildView(std::make_unique<SectionHeaderView>(
        std::move(sections[s].title), s == 0));
    for (const gfx::VectorIcon* fallback_icon : sections[s].icons) {
      const SearchItem& item = flat_items_[flat_idx];
      const bool selected = (flat_idx == selected_index_);
      ++flat_idx;
      std::u16string subtitle = item.subtitle;
      if (subtitle.empty() &&
          (item.kind == SearchItem::Kind::kOpenTab ||
           item.kind == SearchItem::Kind::kBookmark ||
           item.kind == SearchItem::Kind::kHistory) &&
          item.url.is_valid() && !item.url.host().empty() &&
          item.url.host() != "newtab") {
        subtitle = base::UTF8ToUTF16(item.url.host());
      }
      auto* row = results_container_->AddChildView(
          std::make_unique<SearchResultRowButton>(
              item.title, std::move(subtitle), item.icon, fallback_icon,
              selected,
              base::BindRepeating(&RippleUniversalSearchView::ActivateItem,
                                  base::Unretained(this), item)));
      container->result_rows.push_back(row);
    }
  }

  results_container_->SizeToPreferredSize();
  if (scroll_view_) {
    scroll_view_->ClipHeightTo(
        current_query_.empty() ? 0 : kMaxResultsHeight, kMaxResultsHeight);
    if (selected_index_ > 0 &&
        selected_index_ < static_cast<int>(container->result_rows.size())) {
      container->result_rows[selected_index_]->ScrollViewToVisible();
    } else if (selected_index_ <= 0) {
      scroll_view_->ScrollToOffset(gfx::PointF(0, 0));
    }
  }
  if (search_field_) {
    if (selected_index_ >= 0 &&
        selected_index_ < static_cast<int>(container->result_rows.size())) {
      search_field_->GetViewAccessibility().SetActiveDescendant(
          *container->result_rows[selected_index_]);
    } else {
      search_field_->GetViewAccessibility().ClearActiveDescendant();
    }
  }
  PreferredSizeChanged();
  if (bubble_delegate_ &&
      (size().IsEmpty() || size() != GetPreferredSize())) {
    bubble_delegate_->SizeToContents();
  }
}

void RippleUniversalSearchView::ActivateItem(const SearchItem& item) {
  base::WeakPtr<BrowserWindowInterface> browser = browser_;
  base::WeakPtr<RippleSpaceController> space_controller = space_controller_;
  views::View* anchor = anchor_tracker_.view();
  if (GetWidget()) {
    GetWidget()->Close();
  }
  if (!browser) {
    return;
  }

  switch (item.kind) {
    case SearchItem::Kind::kNewFolder:
      if (anchor) {
        ShowFolderDialog(anchor, browser.get(), std::nullopt);
      }
      break;
    case SearchItem::Kind::kNewSpace:
      if (space_controller) {
        space_controller->RequestSpaceEditor(std::nullopt);
      }
      break;
    case SearchItem::Kind::kNewSplitTab: {
      TabStripModel* model = browser->GetTabStripModel();
      if (!model || !browser->GetProfile()) {
        break;
      }
      const int active_idx = model->active_index();
      if (active_idx == TabStripModel::kNoTab) {
        break;
      }
      content::WebContents* active_wc = model->GetWebContentsAt(active_idx);
      if (!active_wc || model->GetSplitForTab(active_idx).has_value()) {
        break;
      }
      content::WebContents* new_wc = chrome::AddAndReturnTabAt(
          browser.get(), GURL(chrome::kChromeUINewTabURL), active_idx + 1,
          /*foreground=*/false, model->GetTabGroupForTab(active_idx),
          model->IsTabPinned(active_idx));
      if (!new_wc) {
        break;
      }
      const int pivot_idx = model->GetIndexOfWebContents(active_wc);
      const int new_idx = model->GetIndexOfWebContents(new_wc);
      if (pivot_idx != TabStripModel::kNoTab &&
          new_idx != TabStripModel::kNoTab && new_idx != pivot_idx &&
          !model->GetSplitForTab(pivot_idx).has_value()) {
        model->AddToNewSplit(
            {pivot_idx, new_idx},
            split_tabs::SplitTabVisualData(
                split_tabs::SplitTabLayout::kSideBySide),
            split_tabs::SplitTabCreatedSource::kToolbarButton);
        const int final_new_idx = model->GetIndexOfWebContents(new_wc);
        if (final_new_idx != TabStripModel::kNoTab) {
          model->ActivateTabAt(final_new_idx);
        }
      }
      break;
    }
    case SearchItem::Kind::kAskAi: {
      std::string utf8 = base::UTF16ToUTF8(current_query_);
      url::RawCanonOutputT<char> encoded;
      url::EncodeUriComponent(utf8, &encoded);
      const GURL target("chrome://ripple-agent/#prompt=" +
                        std::string(encoded.view()));
      browser->OpenURL(
          content::OpenURLParams(target, content::Referrer(),
                                 WindowOpenDisposition::kNewForegroundTab,
                                 ui::PAGE_TRANSITION_LINK, false),
          /*navigation_handle_callback=*/{});
      break;
    }
    case SearchItem::Kind::kOpenTab: {
      if (TabStripModel* model = browser->GetTabStripModel()) {
        if (tabs::TabInterface* tab = item.tab_handle.Get()) {
          const int index = model->GetIndexOfTab(tab);
          if (index != TabStripModel::kNoTab) {
            model->ActivateTabAt(index);
          }
        }
      }
      break;
    }
    case SearchItem::Kind::kBookmark:
    case SearchItem::Kind::kHistory: {
      if (item.url.is_valid()) {
        browser->OpenURL(
            content::OpenURLParams(item.url, content::Referrer(),
                                   WindowOpenDisposition::kNewForegroundTab,
                                   ui::PAGE_TRANSITION_LINK, false),
            /*navigation_handle_callback=*/{});
      }
      break;
    }
    case SearchItem::Kind::kDownload: {
      if (Profile* profile = browser->GetProfile()) {
        if (auto* dm = profile->GetDownloadManager()) {
          if (auto* dl = dm->GetDownloadByGuid(item.download_guid)) {
            dl->OpenDownload();
            return;
          }
        }
      }
      chrome::ShowDownloads(browser.get());
      break;
    }
    case SearchItem::Kind::kSettings: {
      if (item.settings_subpage.empty()) {
        chrome::ShowSettings(browser.get());
      } else {
        chrome::ShowSettingsSubPage(browser.get(), item.settings_subpage);
      }
      break;
    }
  }
}

void RippleUniversalSearchView::RebuildMediaResults() {
  // Category filter strip: All, Images, Docs, Other
  auto* filter_row =
      results_container_->AddChildView(std::make_unique<views::View>());
  filter_row->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kHorizontal,
      gfx::Insets::TLBR(2, 4, 6, 4), 4));

  auto add_chip = [&](MediaCategory cat, std::u16string label) {
    filter_row->AddChildView(std::make_unique<MediaFilterChip>(
        std::move(label), media_category_ == cat,
        base::BindRepeating(&RippleUniversalSearchView::SetMediaCategory,
                            base::Unretained(this), cat)));
  };
  add_chip(MediaCategory::kAll, u"All");
  add_chip(MediaCategory::kImages, u"Images");
  add_chip(MediaCategory::kDocs, u"Docs");
  add_chip(MediaCategory::kOther, u"Other");

  auto* container =
      static_cast<SearchResultsContainerView*>(results_container_.get());
  if (media_loading_) {
    results_container_->AddChildView(
        std::make_unique<SectionHeaderView>(u"Indexing recent files…", true));
  } else if (media_filtered_items_.empty()) {
    results_container_->AddChildView(std::make_unique<SectionHeaderView>(
        current_query_.empty() ? u"No recent media or files found"
                               : u"No matching files",
        true));
  } else {
    constexpr int kGridGap = 8;
    const size_t limit = std::min<size_t>(media_filtered_items_.size(), 50);

    auto* grid =
        results_container_->AddChildView(std::make_unique<views::View>());
    grid->SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical,
        gfx::Insets::TLBR(4, 6, 4, 6), 6));

    views::View* current_row = nullptr;
    for (size_t i = 0; i < limit; ++i) {
      if (i % kMediaGridCols == 0) {
        current_row = grid->AddChildView(std::make_unique<views::View>());
        auto* row_layout =
            current_row->SetLayoutManager(std::make_unique<views::BoxLayout>(
                views::BoxLayout::Orientation::kHorizontal, gfx::Insets(),
                kGridGap));
        row_layout->set_cross_axis_alignment(
            views::BoxLayout::CrossAxisAlignment::kStart);
      }

      const MediaFileItem& item = media_filtered_items_[i];
      const bool selected = (static_cast<int>(i) == selected_index_);
      const std::string key = item.path.AsUTF8Unsafe();
      gfx::ImageSkia cached_thumb;
      const auto thumb_it = loaded_thumbs_.find(key);
      const bool has_cached = thumb_it != loaded_thumbs_.end();
      if (has_cached) {
        cached_thumb = thumb_it->second;
      }

      auto* tile = current_row->AddChildView(
          std::make_unique<MediaFileTileButton>(
              item, cached_thumb, selected,
              base::BindRepeating(&RippleUniversalSearchView::OpenMediaPreview,
                                  base::Unretained(this), item)));
      tile->set_drag_controller(this);
      drag_sources_.emplace(tile, item);
      container->media_tiles.push_back(tile);

      if (!has_cached && !pending_thumbs_.contains(key) && i < 30) {
        pending_thumbs_.insert(key);
        LoadMediaThumbnail(
            item.path, gfx::Size(184, 144),
            base::BindOnce(
                [](base::WeakPtr<RippleUniversalSearchView> view,
                   base::WeakPtr<MediaFileTileButton> tile_ptr,
                   std::string path_key, gfx::ImageSkia thumb) {
                  if (!view) {
                    return;
                  }
                  view->pending_thumbs_.erase(path_key);
                  // Cache even small or failed (null) results so they are not
                  // requested again on subsequent rebuilds.
                  view->loaded_thumbs_[path_key] = thumb;
                  if (tile_ptr && !thumb.isNull()) {
                    tile_ptr->SetThumbnail(thumb);
                  }
                },
                weak_factory_.GetWeakPtr(), tile->GetWeakPtr(), key));
      }
    }
  }

  if (selected_index_ >= static_cast<int>(media_filtered_items_.size())) {
    selected_index_ = media_filtered_items_.empty() ? -1 : 0;
  }

  results_container_->SizeToPreferredSize();
  if (scroll_view_) {
    scroll_view_->ClipHeightTo(
        current_query_.empty() ? 0 : kMaxResultsHeight, kMaxResultsHeight);
    if (selected_index_ > 0 &&
        selected_index_ < static_cast<int>(container->media_tiles.size())) {
      container->media_tiles[selected_index_]->ScrollViewToVisible();
    } else if (selected_index_ <= 0) {
      scroll_view_->ScrollToOffset(gfx::PointF(0, 0));
    }
  }
  if (search_field_) {
    if (selected_index_ >= 0 &&
        selected_index_ < static_cast<int>(container->media_tiles.size())) {
      search_field_->GetViewAccessibility().SetActiveDescendant(
          *container->media_tiles[selected_index_]);
    } else {
      search_field_->GetViewAccessibility().ClearActiveDescendant();
    }
  }
  PreferredSizeChanged();
  if (bubble_delegate_ &&
      (size().IsEmpty() || size() != GetPreferredSize())) {
    bubble_delegate_->SizeToContents();
  }
}

void RippleUniversalSearchView::RebuildMediaPreview() {
  const MediaFileItem& item = *preview_item_;

  // Top Back + Filename row
  auto* top_row =
      results_container_->AddChildView(std::make_unique<views::View>());
  auto* top_layout =
      top_row->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal,
          gfx::Insets::TLBR(2, 2, 6, 4), 8));
  top_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);

  auto* back_btn = top_row->AddChildView(std::make_unique<MediaActionButton>(
      u"‹ Back",
      base::BindRepeating(&RippleUniversalSearchView::CloseMediaPreview,
                          base::Unretained(this))));
  back_btn->SetPreferredSize(gfx::Size(64, 26));

  auto* name_label =
      top_row->AddChildView(std::make_unique<views::Label>(item.name));
  name_label->SetHorizontalAlignment(gfx::ALIGN_RIGHT);
  name_label->SetElideBehavior(gfx::ELIDE_MIDDLE);
  name_label->SetFontList(gfx::FontList().Derive(0, gfx::Font::NORMAL,
                                                  gfx::Font::Weight::MEDIUM));
  name_label->SetAutoColorReadabilityEnabled(false);
  name_label->SetSubpixelRenderingEnabled(false);
  if (const auto* cp = GetColorProvider()) {
    name_label->SetEnabledColor(cp->GetColor(kColorTabForegroundActiveFrameActive));
  }
  top_layout->SetFlexForView(name_label, 1);

  // Large draggable preview card (click/drag out to apps or web pages)
  auto* preview_box =
      results_container_->AddChildView(std::make_unique<views::View>());
  auto* preview_layout =
      preview_box->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kVertical,
          gfx::Insets::TLBR(0, 4, 6, 4), 6));
  preview_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);

  auto* thumb = preview_box->AddChildView(std::make_unique<MediaThumbView>(
      gfx::Size(kPopoverWidth - 24, 174), 10.0f, /*aspect_fill=*/false,
      /*accept_events=*/true));
  if (auto it = loaded_thumbs_.find(item.path.AsUTF8Unsafe());
      it != loaded_thumbs_.end()) {
    thumb->SetImage(it->second);
  }
  thumb->set_drag_controller(this);
  drag_sources_.emplace(thumb, item);

  // Request high-res preview image asynchronously
  LoadMediaThumbnail(
      item.path, gfx::Size(kPopoverWidth - 24, 174),
      base::BindOnce(
          [](base::WeakPtr<RippleUniversalSearchView> view,
             base::WeakPtr<MediaThumbView> thumb_ptr,
             gfx::ImageSkia hi_res) {
            if (!view || !thumb_ptr || hi_res.isNull()) {
              return;
            }
            thumb_ptr->SetImage(hi_res);
          },
          weak_factory_.GetWeakPtr(), thumb->GetWeakPtr()));

  std::u16string meta = FormatMediaSubtitle(item);
  const std::u16string folder =
      item.path.DirName().BaseName().LossyDisplayName();
  if (!folder.empty()) {
    meta += (meta.empty() ? u"" : u" · ") + folder;
  }
  auto* meta_label =
      preview_box->AddChildView(std::make_unique<views::Label>(meta));
  meta_label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  meta_label->SetElideBehavior(gfx::ELIDE_MIDDLE);
  meta_label->SetFontList(gfx::FontList().DeriveWithSizeDelta(-2));
  meta_label->SetAutoColorReadabilityEnabled(false);
  meta_label->SetSubpixelRenderingEnabled(false);
  if (const auto* cp = GetColorProvider()) {
    meta_label->SetEnabledColor(
        SkColorSetA(cp->GetColor(kColorTabForegroundActiveFrameActive), 0x85));
  }

  // Action buttons: Open, Finder, Copy
  auto* actions =
      results_container_->AddChildView(std::make_unique<views::View>());
  auto* actions_layout =
      actions->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal,
          gfx::Insets::TLBR(2, 4, 2, 4), 6));
  actions_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);

  auto* open_btn = actions->AddChildView(std::make_unique<MediaActionButton>(
      u"Open",
      base::BindRepeating(&OpenMediaFile, item.path)));
  actions_layout->SetFlexForView(open_btn, 1);

  auto* finder_btn = actions->AddChildView(std::make_unique<MediaActionButton>(
      u"Finder",
      base::BindRepeating(&RevealMediaFile, item.path)));
  actions_layout->SetFlexForView(finder_btn, 1);

  auto* copy_btn = actions->AddChildView(std::make_unique<MediaActionButton>(
      u"Copy", base::RepeatingClosure()));
  copy_btn->SetCallback(base::BindRepeating(
      [](base::FilePath path, MediaActionButton* btn) {
        CopyMediaFileToClipboard(path);
        btn->SetText(u"Copied");
      },
      item.path, copy_btn));
  actions_layout->SetFlexForView(copy_btn, 1);

  results_container_->SizeToPreferredSize();
  if (scroll_view_) {
    scroll_view_->ClipHeightTo(0, kMaxResultsHeight);
    scroll_view_->ScrollToOffset(gfx::PointF(0, 0));
  }
  PreferredSizeChanged();
  if (bubble_delegate_ &&
      (size().IsEmpty() || size() != GetPreferredSize())) {
    bubble_delegate_->SizeToContents();
  }
}

void RippleUniversalSearchView::MoveSelection(int delta) {
  auto* container =
      static_cast<SearchResultsContainerView*>(results_container_.get());
  const int count = mode_ == Mode::kMedia
                        ? static_cast<int>(container->media_tiles.size())
                        : static_cast<int>(container->result_rows.size());
  if (count <= 0) {
    return;
  }
  const int prev_index = selected_index_;
  if (selected_index_ < 0 || selected_index_ >= count) {
    selected_index_ = delta >= 0 ? 0 : count - 1;
  } else {
    selected_index_ = ((selected_index_ + delta) % count + count) % count;
  }

  if (mode_ == Mode::kMedia) {
    if (prev_index >= 0 && prev_index < count) {
      container->media_tiles[prev_index]->SetSelected(false);
    }
    auto* tile = container->media_tiles[selected_index_].get();
    tile->SetSelected(true);
    tile->ScrollViewToVisible();
    if (search_field_) {
      search_field_->GetViewAccessibility().SetActiveDescendant(*tile);
    }
  } else {
    if (prev_index >= 0 && prev_index < count) {
      container->result_rows[prev_index]->SetSelected(false);
    }
    auto* row = container->result_rows[selected_index_].get();
    row->SetSelected(true);
    row->ScrollViewToVisible();
    if (search_field_) {
      search_field_->GetViewAccessibility().SetActiveDescendant(*row);
    }
  }
}

void RippleUniversalSearchView::ClearSearch() {
  search_field_->SetText(std::u16string());
  clear_button_->SetVisible(false);
  selected_index_ = -1;
  RunQuery(std::u16string());
  search_field_->RequestFocus();
}

BEGIN_METADATA(RippleUniversalSearchView)
END_METADATA

const gfx::VectorIcon& GetSparklesIcon() {
  return kSparklesVectorIcon;
}

void ShowUniversalSearchPopover(views::View* anchor,
                                BrowserWindowInterface* browser,
                                RippleSpaceController* space_controller) {
  if (!anchor || !browser) {
    return;
  }
  auto delegate = std::make_unique<views::BubbleDialogDelegate>(
      anchor, views::BubbleBorder::BOTTOM_LEFT);
  delegate->SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
  delegate->set_margins(gfx::Insets(0));
  delegate->set_corner_radius(14);
  delegate->set_adjust_if_offscreen(true);
  auto* view = delegate->SetContentsView(
      std::make_unique<RippleUniversalSearchView>(browser, space_controller,
                                                  anchor));
  view->set_bubble_delegate(delegate.get());
  delegate->SetInitiallyFocusedView(view->GetFocusView());
  views::BubbleDialogDelegate::CreateBubbleDeprecated(
      std::move(delegate), views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET)
      ->Show();
}

}  // namespace ripple
