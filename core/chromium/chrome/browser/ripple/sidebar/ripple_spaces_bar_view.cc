// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_spaces_bar_view.h"

#include <string>
#include <utility>
#include <vector>

#include "base/base_paths.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/path_service.h"
#include "base/strings/stringprintf.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/ripple/sidebar/ripple_folders_section_view.h"
#include "chrome/browser/ripple/sidebar/ripple_press_animation.h"
#include "chrome/browser/ripple/sidebar/ripple_space_icons.h"
#include "chrome/browser/ripple/sidebar/ripple_theme_picker_view.h"
#include "chrome/browser/ripple/sidebar/ripple_universal_search_view.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/constrained_window/constrained_window_views.h"
#include "components/vector_icons/vector_icons.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/clipboard/clipboard_buffer.h"
#include "ui/base/clipboard/scoped_clipboard_writer.h"
#include "ui/base/interaction/element_identifier.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/models/image_model.h"
#include "ui/base/models/simple_combobox_model.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/base/ui_base_types.h"
#include "ui/base/window_open_disposition.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "cc/paint/paint_flags.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_model_host.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/widget/widget.h"
#include "ui/views/controls/menu/menu_runner.h"

namespace ripple {

namespace {

// Zen's bottom bar: 32 DIP hit targets (3 px gap); shrinks to small dots when
// narrow.
constexpr int kButtonSize = 32;
constexpr int kButtonSpacing = 3;
constexpr int kButtonCornerRadius = 8;
constexpr int kIconSize = 16;
constexpr SkAlpha kInactiveAlpha = 0xB3;  // 70%, matching Zen workspaces bar

// Menus of the Spaces bar.
constexpr int kEditCommand = 1;
constexpr int kDeleteCommand = 2;
constexpr int kNewFolderCommand = 3;
constexpr int kNewSpaceCommand = 4;
constexpr int kThemeCommand = 5;

// The icon picker: every icon but Home's, with its label.
}  // namespace

// One Space in the bar, drawn with its icon (Material Symbols, as in Chrome).
class RippleSpaceButton : public views::Button {
  METADATA_HEADER(RippleSpaceButton, views::Button)

 public:
  RippleSpaceButton(PressedCallback callback, Space space)
      : views::Button(std::move(callback)), space_(std::move(space)) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    SetPreferredSize(gfx::Size(kButtonSize, kButtonSize));
    SetTooltipText(space_.name);
    GetViewAccessibility().SetName(space_.name);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  kButtonCornerRadius);
  }
  RippleSpaceButton(const RippleSpaceButton&) = delete;
  RippleSpaceButton& operator=(const RippleSpaceButton&) = delete;
  ~RippleSpaceButton() override = default;

  const std::string& space_id() const { return space_.id; }
  const Space& space() const { return space_; }

  void SetActive(bool active) {
    if (active_ == active) {
      return;
    }
    active_ = active;
    GetViewAccessibility().SetIsSelected(active);
    SchedulePaint();
  }

  // views::Button:
  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* colors = GetColorProvider();
    if (!colors) {
      return;
    }
    const gfx::RectF bounds(GetLocalBounds());
    const bool highlighted =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    const bool dot_mode = width() < kIconSize + 6;
    const SkColor foreground = colors->GetColor(kColorToolbarButtonIcon);
    const SkAlpha alpha =
        active_ || highlighted ? SK_AlphaOPAQUE : kInactiveAlpha;

    if (dot_mode) {
      // Arc: too many Spaces to fit as full icons, so show compact dots at
      // rest and reveal the Space's icon on hover.
      if (highlighted) {
        cc::PaintFlags bg;
        bg.setAntiAlias(true);
        bg.setColor(colors->GetColor(kColorToolbarInkDropHover));
        canvas->DrawRoundRect(bounds, 6.f, bg);
        const int icon_size = std::clamp(width() - 2, 10, 14);
        const gfx::ImageSkia icon = gfx::CreateVectorIcon(
            *GetSpaceIcon(space_.icon).icon, icon_size, foreground);
        canvas->DrawImageInt(icon, (width() - icon.width()) / 2,
                             (height() - icon.height()) / 2);
      } else {
        cc::PaintFlags dot;
        dot.setAntiAlias(true);
        dot.setColor(SkColorSetA(foreground, alpha));
        canvas->DrawCircle(bounds.CenterPoint(), active_ ? 3.2f : 2.1f, dot);
      }
      return;
    }

    if (highlighted) {
      cc::PaintFlags bg;
      bg.setAntiAlias(true);
      bg.setColor(colors->GetColor(kColorToolbarInkDropHover));
      canvas->DrawRoundRect(bounds, kButtonCornerRadius, bg);
    }

    if (active_ && !highlighted) {
      // Arc: the active Space sits on a soft pill.
      cc::PaintFlags bg;
      bg.setAntiAlias(true);
      bg.setColor(SkColorSetA(foreground, 0x24));
      canvas->DrawRoundRect(bounds, kButtonCornerRadius, bg);
    }
    const gfx::ImageSkia icon = gfx::CreateVectorIcon(
        *GetSpaceIcon(space_.icon).icon, kIconSize,
        SkColorSetA(foreground, alpha));
    canvas->DrawImageInt(icon, (width() - icon.width()) / 2,
                         (height() - icon.height()) / 2);
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    SchedulePaint();
  }

 private:
  const Space space_;
  bool active_ = false;
};

BEGIN_METADATA(RippleSpaceButton)
END_METADATA

namespace {

// Holds the Space buttons. When a row doesn't fit (many Spaces in a narrow
// sidebar) the buttons shrink, down to dots, so "+" always stays visible.
class SpacesStrip : public views::View {
  METADATA_HEADER(SpacesStrip, views::View)

 public:
  void set_horizontal(bool horizontal) {
    horizontal_ = horizontal;
    InvalidateLayout();
  }

  gfx::Size GetMinimumSize() const override {
    return horizontal_ ? gfx::Size(0, kButtonSize) : View::GetMinimumSize();
  }

  void Layout(PassKey) override {
    LayoutSuperclass<views::View>(this);
    const int count = static_cast<int>(children().size());
    if (!horizontal_ || count == 0) {
      return;
    }
    const int needed = count * kButtonSize + (count - 1) * kButtonSpacing;
    if (needed <= width()) {
      return;
    }
    const int cell =
        std::max(10, (width() - (count - 1) * kButtonSpacing) / count);
    int x = 0;
    for (views::View* child : children()) {
      child->SetBounds(x, (height() - kButtonSize) / 2, cell, kButtonSize);
      x += cell + kButtonSpacing;
    }
  }

 private:
  bool horizontal_ = true;
};

BEGIN_METADATA(SpacesStrip)
END_METADATA

}  // namespace

RippleSpacesBarView::RippleSpacesBarView(BrowserWindowInterface* browser)
    : browser_(browser),
      controller_(std::make_unique<RippleSpaceController>(browser)) {
  layout_ = SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kHorizontal, gfx::Insets(),
      kButtonSpacing));
  // Expanded: one row on the bottom edge of the space the footer gives us.
  layout_->set_cross_axis_alignment(views::BoxLayout::CrossAxisAlignment::kEnd);

  auto make_icon_button = [](const gfx::VectorIcon& icon,
                                 base::RepeatingClosure action,
                                 std::u16string label) {
    auto button = views::CreateVectorImageButtonWithNativeTheme(
        std::move(action), icon, kIconSize, kColorToolbarButtonIcon,
        kColorToolbarButtonIconInactive, kColorToolbarButtonIcon);
    button->SetPreferredSize(gfx::Size(kButtonSize, kButtonSize));
    button->SetFocusBehavior(views::View::FocusBehavior::ALWAYS);
    button->SetTooltipText(label);
    button->GetViewAccessibility().SetName(label);
    views::InstallRoundRectHighlightPathGenerator(button.get(), gfx::Insets(),
                                                  kButtonCornerRadius);
    return button;
  };

  spaces_container_ = AddChildView(std::make_unique<SpacesStrip>());
  layout_->SetFlexForView(spaces_container_, 1000, /*use_min_size=*/true);
  spaces_layout_ =
      spaces_container_->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal, gfx::Insets(),
          kButtonSpacing));
  spaces_layout_->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);
  spaces_layout_->set_main_axis_alignment(
      views::BoxLayout::MainAxisAlignment::kStart);

  new_space_button_ = AddChildView(make_icon_button(
      GetSparklesIcon(),
      base::BindRepeating(&RippleSpacesBarView::ShowUniversalSearch,
                          base::Unretained(this)),
      u"Search, Ask AI, or Create"));

  controller_->AddObserver(this);
  RebuildSpaceButtons();
}

RippleSpacesBarView::~RippleSpacesBarView() {
  controller_->RemoveObserver(this);
}

void RippleSpacesBarView::AddedToWidget() {
  controller_->ApplyTint();
}

void RippleSpacesBarView::SetCollapsed(bool collapsed) {
  if (collapsed_ == collapsed) {
    return;
  }
  collapsed_ = collapsed;
  const auto orientation = collapsed
                               ? views::BoxLayout::Orientation::kVertical
                               : views::BoxLayout::Orientation::kHorizontal;
  layout_->SetOrientation(orientation);
  spaces_layout_->SetOrientation(orientation);
  spaces_layout_->set_main_axis_alignment(
      collapsed ? views::BoxLayout::MainAxisAlignment::kEnd
                : views::BoxLayout::MainAxisAlignment::kStart);
  static_cast<SpacesStrip*>(spaces_container_.get())
      ->set_horizontal(!collapsed);
  layout_->SetFlexForView(spaces_container_, collapsed ? 0 : 1000,
                          /*use_min_size=*/true);
  // Collapsed: a column stacked against the bottom edge instead.
  layout_->set_main_axis_alignment(
      collapsed ? views::BoxLayout::MainAxisAlignment::kEnd
                : views::BoxLayout::MainAxisAlignment::kStart);
  layout_->set_cross_axis_alignment(
      collapsed ? views::BoxLayout::CrossAxisAlignment::kCenter
                : views::BoxLayout::CrossAxisAlignment::kEnd);
  // The collapsed strip is one tab wide: keep the Space buttons only.
  new_space_button_->SetVisible(!collapsed);
  InvalidateLayout();
}

void RippleSpacesBarView::ShowUniversalSearch() {
  ShowUniversalSearchPopover(new_space_button_, browser_, controller_.get());
}

void RippleSpacesBarView::OnSpacesChanged() {
  RebuildSpaceButtons();
}

void RippleSpacesBarView::OnActiveSpaceChanged() {
  if (controller_->GetSpaces().size() > 10) {
    RebuildSpaceButtons();
    return;
  }
  UpdateActiveButton();
}

void RippleSpacesBarView::RebuildSpaceButtons() {
  spaces_container_->RemoveAllChildViews();
  std::vector<Space> spaces = controller_->GetSpaces();
  constexpr size_t kMaxBarSpaces = 10;
  size_t start = 0;
  size_t end = spaces.size();
  if (spaces.size() > kMaxBarSpaces) {
    const auto it = std::ranges::find(spaces, controller_->active_space_id(),
                                      &Space::id);
    const size_t active_idx =
        it == spaces.end() ? 0 : static_cast<size_t>(it - spaces.begin());
    start = active_idx > kMaxBarSpaces / 2 ? active_idx - kMaxBarSpaces / 2 : 0;
    if (start + kMaxBarSpaces > spaces.size()) {
      start = spaces.size() - kMaxBarSpaces;
    }
    end = start + kMaxBarSpaces;
  }
  for (size_t i = start; i < end; ++i) {
    Space& space = spaces[i];
    const std::string id = space.id;
    auto* button =
        spaces_container_->AddChildView(std::make_unique<RippleSpaceButton>(
            base::BindRepeating(&RippleSpaceController::SwitchTo,
                                base::Unretained(controller_.get()), id),
            std::move(space)));
    button->set_context_menu_controller(this);
  }
  UpdateActiveButton();
}

void RippleSpacesBarView::UpdateActiveButton() {
  for (views::View* child : spaces_container_->children()) {
    auto* button = static_cast<RippleSpaceButton*>(child);
    button->SetActive(button->space_id() == controller_->active_space_id());
  }
  InvalidateLayout();
}

void RippleSpacesBarView::ShowContextMenuForViewImpl(
    views::View* source,
    const gfx::Point& point,
    ui::mojom::MenuSourceType source_type) {
  menu_space_ = static_cast<RippleSpaceButton*>(source)->space();
  menu_model_ = std::make_unique<ui::SimpleMenuModel>(this);
  menu_model_->AddItem(kThemeCommand, u"Change Theme…");
  if (menu_space_.id != kHomeSpaceId) {
    menu_model_->AddItem(kEditCommand, u"Edit Space…");
    menu_model_->AddSeparator(ui::NORMAL_SEPARATOR);
    menu_model_->AddItem(kDeleteCommand, u"Delete Space…");
  }
  menu_runner_ = std::make_unique<views::MenuRunner>(
      menu_model_.get(), views::MenuRunner::CONTEXT_MENU);
  menu_runner_->RunMenuAt(GetWidget(), nullptr, gfx::Rect(point, gfx::Size()),
                          views::MenuAnchorPosition::kTopLeft, source_type);
}

void RippleSpacesBarView::ExecuteCommand(int command_id, int event_flags) {
  if (command_id == kNewFolderCommand) {
    ShowFolderDialog(new_space_button_, browser_.get(), std::nullopt);
    return;
  }
  if (command_id == kNewSpaceCommand) {
    controller_->RequestSpaceEditor(std::nullopt);
    return;
  }
  if (command_id == kThemeCommand) {
    base::WeakPtr<views::Widget> host_widget =
        GetWidget() ? GetWidget()->GetWeakPtr() : nullptr;
    ShowThemePickerPopover(
        this, browser_, menu_space_.color,
        base::BindRepeating(
            [](base::WeakPtr<views::Widget> widget,
               std::optional<SkColor> color) {
              if (widget) {
                widget->SetUserColorOverride(color);
              }
            },
            host_widget),
        base::BindRepeating(
            [](base::WeakPtr<RippleSpaceController> ctrl, std::string space_id,
               std::optional<SkColor> color) {
              if (ctrl) {
                ctrl->SetSpaceColor(space_id, color);
              }
            },
            controller_->GetWeakPtr(), menu_space_.id));
    return;
  }
  if (command_id == kEditCommand) {
    controller_->RequestSpaceEditor(menu_space_);
    return;
  }
  if (command_id == kDeleteCommand) {
    ShowDeleteSpaceDialog(GetWidget(), controller_.get(), menu_space_);
  }
}

void ShowDeleteSpaceDialog(views::Widget* widget,
                           RippleSpaceController* controller,
                           const Space& space) {
  ui::DialogModel::Builder builder;
  builder.SetTitle(u"Delete \u201c" + space.name + u"\u201d?")
      .AddParagraph(ui::DialogModelLabel(
          u"Its tabs close, and its cookies, logins and site data are "
          u"deleted. This can't be undone."))
      .AddOkButton(base::BindOnce(&RippleSpaceController::DeleteSpace,
                                  controller->GetWeakPtr(), space.id),
                   ui::DialogModel::Button::Params()
                       .SetLabel(u"Delete")
                       .SetStyle(ui::ButtonStyle::kDefault))
      .AddCancelButton(base::DoNothing())
      .OverrideDefaultButton(ui::mojom::DialogButton::kCancel);
  constrained_window::ShowBrowserModal(builder.Build(),
                                       widget->GetNativeWindow());
}

BEGIN_METADATA(RippleSpacesBarView)
END_METADATA

}  // namespace ripple
