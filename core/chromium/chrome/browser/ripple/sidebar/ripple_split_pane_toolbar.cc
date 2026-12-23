// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_split_pane_toolbar.h"

#include <algorithm>
#include <string>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/tabs/split_tab_metrics.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/webui_url_constants.h"
#include "components/split_tabs/split_tab_id.h"
#include "components/split_tabs/split_tab_visual_data.h"
#include "components/tabs/public/split_tab_data.h"
#include "components/tabs/public/tab_interface.h"
#include "components/url_formatter/elide_url.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/base/clipboard/scoped_clipboard_writer.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/focus/focus_manager.h"

namespace ripple {

namespace {

constexpr int kButtonSize = 24;
constexpr int kIconSize = 14;
constexpr int kHorizontalPadding = 8;
constexpr int kButtonGap = 2;

class ToolbarImageButton : public views::ImageButton {
 public:
  ToolbarImageButton(views::Button::PressedCallback callback,
                     base::RepeatingClosure on_focus_changed)
      : views::ImageButton(std::move(callback)),
        on_focus_changed_(std::move(on_focus_changed)) {}
  ~ToolbarImageButton() override = default;

  void OnFocus() override {
    views::ImageButton::OnFocus();
    if (on_focus_changed_) {
      on_focus_changed_.Run();
    }
  }

  void OnBlur() override {
    views::ImageButton::OnBlur();
    if (on_focus_changed_) {
      on_focus_changed_.Run();
    }
  }

 private:
  base::RepeatingClosure on_focus_changed_;
};

std::unique_ptr<views::ImageButton> MakeToolbarButton(
    views::Button::PressedCallback callback,
    const std::u16string& tooltip,
    base::RepeatingClosure on_focus_changed) {
  auto btn = std::make_unique<ToolbarImageButton>(std::move(callback),
                                                  std::move(on_focus_changed));
  btn->SetPreferredSize(gfx::Size(kButtonSize, kButtonSize));
  btn->SetImageHorizontalAlignment(views::ImageButton::ALIGN_CENTER);
  btn->SetImageVerticalAlignment(views::ImageButton::ALIGN_MIDDLE);
  btn->SetTooltipText(tooltip);
  btn->SetFocusBehavior(views::View::FocusBehavior::ALWAYS);
  return btn;
}

std::u16string FormatDomainLabel(content::WebContents* wc) {
  if (!wc) {
    return std::u16string();
  }
  const GURL& url = wc->GetVisibleURL();
  if (!url.is_valid() || url.is_empty()) {
    return u"New Tab";
  }
  if (url.SchemeIs(content::kChromeUIScheme) &&
      url.host() == chrome::kChromeUINewTabHost) {
    return u"New Tab";
  }
  std::u16string formatted = url_formatter::FormatUrlForSecurityDisplay(
      url, url_formatter::SchemeDisplay::OMIT_HTTP_AND_HTTPS);
  if (formatted.empty()) {
    return base::UTF8ToUTF16(url.spec());
  }
  return formatted;
}

}  // namespace

RippleSplitPaneToolbar::RippleSplitPaneToolbar(
    BrowserWindowInterface* browser,
    views::WebView* contents_view)
    : browser_(browser), contents_view_(contents_view) {
  SetVisible(false);
  SetNotifyEnterExitOnChild(true);
  GetViewAccessibility().SetRole(ax::mojom::Role::kToolbar);
  GetViewAccessibility().SetName(u"Split pane toolbar");

  auto on_focus_changed = base::BindRepeating(
      &RippleSplitPaneToolbar::UpdateVisuals, base::Unretained(this));

  back_button_ = AddChildView(MakeToolbarButton(
      base::BindRepeating(&RippleSplitPaneToolbar::OnBackPressed,
                          base::Unretained(this)),
      u"Back", on_focus_changed));
  forward_button_ = AddChildView(MakeToolbarButton(
      base::BindRepeating(&RippleSplitPaneToolbar::OnForwardPressed,
                          base::Unretained(this)),
      u"Forward", on_focus_changed));
  reload_button_ = AddChildView(MakeToolbarButton(
      base::BindRepeating(&RippleSplitPaneToolbar::OnReloadPressed,
                          base::Unretained(this)),
      u"Reload", on_focus_changed));

  domain_label_ = AddChildView(std::make_unique<views::Label>());
  domain_label_->SetHorizontalAlignment(gfx::ALIGN_CENTER);
  domain_label_->SetElideBehavior(gfx::ELIDE_TAIL);
  domain_label_->SetSubpixelRenderingEnabled(false);
  domain_label_->SetFontList(
      domain_label_->font_list().DeriveWithSizeDelta(-1));

  split_menu_button_ = AddChildView(MakeToolbarButton(
      base::BindRepeating(&RippleSplitPaneToolbar::OnSplitMenuPressed,
                          base::Unretained(this)),
      u"Split View options", on_focus_changed));
  close_button_ = AddChildView(MakeToolbarButton(
      base::BindRepeating(&RippleSplitPaneToolbar::OnClosePressed,
                          base::Unretained(this)),
      u"Close split pane", on_focus_changed));
}

RippleSplitPaneToolbar::~RippleSplitPaneToolbar() = default;

void RippleSplitPaneToolbar::UpdateState(bool is_in_split, bool is_active) {
  is_in_split_ = is_in_split;
  is_active_ = is_active;
  SetVisible(is_in_split_);
  if (is_in_split_) {
    UpdateContents();
  } else {
    Observe(nullptr);
  }
}

void RippleSplitPaneToolbar::UpdateContents() {
  // IMPORTANT: Always use web_contents() (never GetWebContents()), because
  // views::WebView::GetWebContents() lazily allocates an orphan WebContents
  // with no TabInterface if none is attached yet.
  content::WebContents* wc =
      (is_in_split_ && contents_view_) ? contents_view_->web_contents()
                                       : nullptr;
  if (web_contents() != wc) {
    Observe(wc);
  }
  UpdateVisuals();
}

void RippleSplitPaneToolbar::SetTopCornerRadii(float upper_left,
                                               float upper_right) {
  if (upper_left_radius_ == upper_left && upper_right_radius_ == upper_right) {
    return;
  }
  upper_left_radius_ = upper_left;
  upper_right_radius_ = upper_right;
  SchedulePaint();
}

gfx::Size RippleSplitPaneToolbar::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return gfx::Size(available_size.width().value_or(200), kHeight);
}

void RippleSplitPaneToolbar::Layout(PassKey) {
  const int w = width();
  const int h = height();
  const int btn_y = (h - kButtonSize) / 2;

  int left_x = kHorizontalPadding;
  back_button_->SetBounds(left_x, btn_y, kButtonSize, kButtonSize);
  left_x += kButtonSize + kButtonGap;
  forward_button_->SetBounds(left_x, btn_y, kButtonSize, kButtonSize);
  left_x += kButtonSize + kButtonGap;

  if (reload_button_->GetVisible()) {
    reload_button_->SetBounds(left_x, btn_y, kButtonSize, kButtonSize);
    left_x += kButtonSize + kButtonGap;
  } else {
    reload_button_->SetBounds(0, 0, 0, 0);
  }

  int right_x = w - kHorizontalPadding;
  right_x -= kButtonSize;
  close_button_->SetBounds(right_x, btn_y, kButtonSize, kButtonSize);

  if (split_menu_button_->GetVisible()) {
    right_x -= kButtonGap + kButtonSize;
    split_menu_button_->SetBounds(right_x, btn_y, kButtonSize, kButtonSize);
  } else {
    split_menu_button_->SetBounds(0, 0, 0, 0);
  }

  // Center the domain label symmetrically between left and right controls.
  const int max_side = std::max(left_x + 6, (w - right_x) + 6);
  const int label_w = std::max(0, w - 2 * max_side);
  domain_label_->SetBounds(max_side, 0, label_w, h);
}

void RippleSplitPaneToolbar::OnPaint(gfx::Canvas* canvas) {
  const auto* colors = GetColorProvider();
  if (!colors) {
    return;
  }

  const SkVector radii[4] = {
      {upper_left_radius_, upper_left_radius_},
      {upper_right_radius_, upper_right_radius_},
      {0.0f, 0.0f},
      {0.0f, 0.0f},
  };
  SkRRect rrect;
  rrect.setRectRadii(gfx::RectToSkRect(GetLocalBounds()), radii);
  canvas->Save();
  canvas->ClipPath(SkPath::RRect(rrect), true);

  const SkColor bg = colors->GetColor(kColorToolbar);
  canvas->FillRect(GetLocalBounds(), bg);

  // Subtle 1px bottom hairline separator between the pane toolbar and page.
  const SkColor fg = colors->GetColor(kColorToolbarText);
  cc::PaintFlags sep;
  sep.setColor(SkColorSetA(fg, 0x18));
  sep.setStrokeWidth(1.0f);
  const float y = static_cast<float>(height()) - 0.5f;
  canvas->DrawLine(gfx::PointF(0.0f, y),
                   gfx::PointF(static_cast<float>(width()), y), sep);
  canvas->Restore();
}

void RippleSplitPaneToolbar::OnThemeChanged() {
  views::View::OnThemeChanged();
  UpdateVisuals();
}

bool RippleSplitPaneToolbar::OnMousePressed(const ui::MouseEvent& event) {
  if (event.IsOnlyLeftMouseButton()) {
    ActivatePaneTab();
    return true;
  }
  return views::View::OnMousePressed(event);
}

void RippleSplitPaneToolbar::OnMouseEntered(const ui::MouseEvent& event) {
  if (!hovered_) {
    hovered_ = true;
    UpdateVisuals();
  }
}

void RippleSplitPaneToolbar::OnMouseExited(const ui::MouseEvent& event) {
  if (hovered_) {
    hovered_ = false;
    UpdateVisuals();
  }
}

void RippleSplitPaneToolbar::PrimaryPageChanged(content::Page& page) {
  UpdateVisuals();
}

void RippleSplitPaneToolbar::DidFinishNavigation(
    content::NavigationHandle* navigation_handle) {
  if (navigation_handle->IsInPrimaryMainFrame()) {
    UpdateVisuals();
  }
}

void RippleSplitPaneToolbar::TitleWasSet(content::NavigationEntry* entry) {
  UpdateVisuals();
}

void RippleSplitPaneToolbar::WebContentsDestroyed() {
  UpdateVisuals();
}

void RippleSplitPaneToolbar::UpdateVisuals() {
  if (!is_in_split_) {
    return;
  }

  const auto* colors = GetColorProvider();
  const SkColor active_fg =
      colors ? colors->GetColor(kColorToolbarText) : SK_ColorWHITE;
  const SkColor icon_color =
      is_active_ ? SkColorSetA(active_fg, 0xCC) : SkColorSetA(active_fg, 0x66);
  const SkColor disabled_color = SkColorSetA(active_fg, 0x33);

  auto set_icon = [&](views::ImageButton* btn, const gfx::VectorIcon& icon) {
    btn->SetImageModel(
        views::Button::STATE_NORMAL,
        ui::ImageModel::FromVectorIcon(icon, icon_color, kIconSize));
    btn->SetImageModel(
        views::Button::STATE_HOVERED,
        ui::ImageModel::FromVectorIcon(icon, active_fg, kIconSize));
    btn->SetImageModel(
        views::Button::STATE_PRESSED,
        ui::ImageModel::FromVectorIcon(icon, active_fg, kIconSize));
    btn->SetImageModel(
        views::Button::STATE_DISABLED,
        ui::ImageModel::FromVectorIcon(icon, disabled_color, kIconSize));
  };

  set_icon(back_button_, vector_icons::kBackArrowChromeRefreshOldIcon);
  set_icon(forward_button_, vector_icons::kForwardArrowChromeRefreshOldIcon);
  set_icon(reload_button_, vector_icons::kReloadChromeRefreshOldIcon);
  set_icon(split_menu_button_, kSplitSceneIcon);
  set_icon(close_button_, vector_icons::kCloseIcon);

  content::WebContents* wc = web_contents();
  back_button_->SetEnabled(wc && wc->GetController().CanGoBack());
  forward_button_->SetEnabled(wc && wc->GetController().CanGoForward());
  const auto* focus_manager = GetFocusManager();
  const bool has_focus_within =
      focus_manager && focus_manager->GetFocusedView() &&
      Contains(focus_manager->GetFocusedView());
  reload_button_->SetVisible(is_active_ || hovered_ || has_focus_within);
  split_menu_button_->SetVisible(is_active_ || hovered_ || has_focus_within);

  domain_label_->SetText(FormatDomainLabel(wc));
  domain_label_->SetEnabledColor(
      is_active_ ? SkColorSetA(active_fg, 0xE6) : SkColorSetA(active_fg, 0x80));

  InvalidateLayout();
  SchedulePaint();
}

int RippleSplitPaneToolbar::GetPaneTabIndex() const {
  if (!browser_ || !web_contents()) {
    return TabStripModel::kNoTab;
  }
  return browser_->GetTabStripModel()->GetIndexOfWebContents(web_contents());
}

bool RippleSplitPaneToolbar::IsPaneFirstInSplit() const {
  const int index = GetPaneTabIndex();
  if (index == TabStripModel::kNoTab || !browser_) {
    return true;
  }
  TabStripModel* model = browser_->GetTabStripModel();
  auto split_id = model->GetSplitForTab(index);
  if (!split_id.has_value()) {
    return true;
  }
  auto* split_data = model->GetSplitData(*split_id);
  if (!split_data) {
    return true;
  }
  const auto tabs = split_data->ListTabs();
  return !tabs.empty() && tabs.front()->GetContents() == web_contents();
}

bool RippleSplitPaneToolbar::IsStackedLayout() const {
  const int index = GetPaneTabIndex();
  if (index == TabStripModel::kNoTab || !browser_) {
    return false;
  }
  TabStripModel* model = browser_->GetTabStripModel();
  auto split_id = model->GetSplitForTab(index);
  if (!split_id.has_value()) {
    return false;
  }
  auto* split_data = model->GetSplitData(*split_id);
  return split_data && split_data->visual_data()->split_layout() ==
                           split_tabs::SplitTabLayout::kStacked;
}

void RippleSplitPaneToolbar::ActivatePaneTab() {
  const int index = GetPaneTabIndex();
  if (index != TabStripModel::kNoTab && browser_) {
    browser_->GetTabStripModel()->ActivateTabAt(index);
  }
}

void RippleSplitPaneToolbar::OnBackPressed() {
  ActivatePaneTab();
  if (web_contents() && web_contents()->GetController().CanGoBack()) {
    web_contents()->GetController().GoBack();
  }
}

void RippleSplitPaneToolbar::OnForwardPressed() {
  ActivatePaneTab();
  if (web_contents() && web_contents()->GetController().CanGoForward()) {
    web_contents()->GetController().GoForward();
  }
}

void RippleSplitPaneToolbar::OnReloadPressed() {
  ActivatePaneTab();
  if (web_contents()) {
    web_contents()->GetController().Reload(content::ReloadType::NORMAL, true);
  }
}

void RippleSplitPaneToolbar::OnSplitMenuPressed() {
  ActivatePaneTab();

  menu_model_ = std::make_unique<ui::SimpleMenuModel>(this);
  const bool stacked = IsStackedLayout();

  menu_model_->AddItem(kMoveLeft, stacked ? u"Move Up" : u"Move Left");
  menu_model_->AddItem(kMoveRight, stacked ? u"Move Down" : u"Move Right");
  menu_model_->AddSeparator(ui::NORMAL_SEPARATOR);
  menu_model_->AddItem(kAddRightSplit, u"Add Right Split");
  menu_model_->AddItem(kAddLeftSplit, u"Add Left Split");
  menu_model_->AddSeparator(ui::NORMAL_SEPARATOR);
  menu_model_->AddItem(kSeparateFromSplit, u"Separate Tab from Split");
  menu_model_->AddItem(
      kToggleOrientation,
      stacked ? u"Convert to Horizontal Split View"
              : u"Convert to Vertical Split View");
  menu_model_->AddSeparator(ui::NORMAL_SEPARATOR);
  menu_model_->AddItem(kCopySplitLinks, u"Copy Split Links");

  menu_runner_ = std::make_unique<views::MenuRunner>(
      menu_model_.get(),
      views::MenuRunner::HAS_MNEMONICS | views::MenuRunner::CONTEXT_MENU);
  const gfx::Rect anchor = split_menu_button_->GetAnchorBoundsInScreen();
  menu_runner_->RunMenuAt(
      GetWidget(), nullptr, anchor, views::MenuAnchorPosition::kTopRight,
      ui::mojom::MenuSourceType::kMouse);
}

void RippleSplitPaneToolbar::OnClosePressed() {
  const int index = GetPaneTabIndex();
  if (index != TabStripModel::kNoTab && browser_) {
    browser_->GetTabStripModel()->CloseWebContentsAt(
        index, TabCloseTypes::CLOSE_USER_GESTURE |
                   TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
  }
}

bool RippleSplitPaneToolbar::IsCommandIdEnabled(int command_id) const {
  if (command_id == kMoveLeft) {
    return !IsPaneFirstInSplit();
  }
  if (command_id == kMoveRight) {
    return IsPaneFirstInSplit();
  }
  return true;
}

void RippleSplitPaneToolbar::ExecuteCommand(int command_id, int event_flags) {
  const int index = GetPaneTabIndex();
  if (index == TabStripModel::kNoTab || !browser_) {
    return;
  }
  TabStripModel* model = browser_->GetTabStripModel();
  auto split_id = model->GetSplitForTab(index);
  if (!split_id.has_value()) {
    return;
  }

  switch (command_id) {
    case kMoveLeft:
    case kMoveRight:
      model->ReverseTabsInSplit(*split_id);
      break;
    case kAddRightSplit:
      ReplacePartnerWithNewTab(/*add_on_right=*/true);
      break;
    case kAddLeftSplit:
      ReplacePartnerWithNewTab(/*add_on_right=*/false);
      break;
    case kSeparateFromSplit:
      model->RemoveSplit(*split_id);
      break;
    case kToggleOrientation: {
      const auto new_layout = IsStackedLayout()
                                  ? split_tabs::SplitTabLayout::kSideBySide
                                  : split_tabs::SplitTabLayout::kStacked;
      model->UpdateSplitLayout(*split_id, new_layout);
      break;
    }
    case kCopySplitLinks: {
      auto* split_data = model->GetSplitData(*split_id);
      if (!split_data) {
        break;
      }
      std::string joined;
      for (tabs::TabInterface* tab : split_data->ListTabs()) {
        if (content::WebContents* wc = tab->GetContents()) {
          if (!joined.empty()) {
            joined.push_back('\n');
          }
          joined += wc->GetVisibleURL().spec();
        }
      }
      if (!joined.empty()) {
        ui::ScopedClipboardWriter scw(ui::ClipboardBuffer::kCopyPaste);
        scw.WriteText(base::UTF8ToUTF16(joined));
      }
      break;
    }
    default:
      break;
  }
}

void RippleSplitPaneToolbar::ReplacePartnerWithNewTab(bool add_on_right) {
  const int index = GetPaneTabIndex();
  if (index == TabStripModel::kNoTab || !browser_ || !web_contents()) {
    return;
  }
  TabStripModel* model = browser_->GetTabStripModel();
  auto split_id = model->GetSplitForTab(index);
  if (!split_id.has_value()) {
    return;
  }

  content::WebContents* current_wc = web_contents();
  const bool was_pinned = model->IsTabPinned(index);
  const auto group = model->GetTabGroupForTab(index);
  const auto layout = IsStackedLayout()
                          ? split_tabs::SplitTabLayout::kStacked
                          : split_tabs::SplitTabLayout::kSideBySide;

  // Separate existing split (preserving the previous partner as a normal tab)
  // and open a fresh new tab in split on the requested side of `current_wc`.
  model->RemoveSplit(*split_id);

  const int current_idx = model->GetIndexOfWebContents(current_wc);
  if (current_idx == TabStripModel::kNoTab) {
    return;
  }
  model->ActivateTabAt(current_idx);

  const int insert_idx = current_idx + (add_on_right ? 1 : 0);
  content::WebContents* new_wc = chrome::AddAndReturnTabAt(
      browser_, GURL(chrome::kChromeUINewTabURL), insert_idx,
      /*foreground=*/false, group, was_pinned);
  if (!new_wc) {
    return;
  }

  const int partner_idx = model->GetIndexOfWebContents(current_wc);
  const int new_tab_idx = model->GetIndexOfWebContents(new_wc);
  if (partner_idx != TabStripModel::kNoTab &&
      new_tab_idx != TabStripModel::kNoTab && new_tab_idx != partner_idx) {
    model->ActivateTabAt(partner_idx);
    model->AddToNewSplit(
        {partner_idx, new_tab_idx}, split_tabs::SplitTabVisualData(layout),
        split_tabs::SplitTabCreatedSource::kToolbarButton);
    const int final_new_idx = model->GetIndexOfWebContents(new_wc);
    if (final_new_idx != TabStripModel::kNoTab) {
      model->ActivateTabAt(final_new_idx);
    }
  }
}

BEGIN_METADATA(RippleSplitPaneToolbar)
END_METADATA

}  // namespace ripple
