// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/omnibox/ripple_adblock_button.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/extensions/extension_view_host.h"
#include "chrome/browser/extensions/extension_view_host_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ripple/omnibox/ripple_omnibox_features.h"
#include "chrome/browser/ripple/omnibox/ripple_ublock_icon.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/extensions/extension_popup_types.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/omnibox/omnibox_theme.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/extensions/extension_popup.h"
#include "components/ripple_services/extension_ids.h"
#include "components/sessions/content/session_tab_helper.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_action.h"
#include "extensions/browser/extension_action_manager.h"
#include "extensions/common/extension.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/bubble/bubble_anchor.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/highlight_path_generator.h"

namespace ripple {

namespace {

int GetAdblockIconSize() {
  return GetLayoutConstant(LayoutConstant::kLocationBarTrailingIconSize);
}

gfx::Size GetAdblockButtonSize() {
  const int icon_size = GetAdblockIconSize();
  const gfx::Insets insets =
      GetLayoutInsets(LOCATION_BAR_PAGE_ACTION_ICON_PADDING);
  return gfx::Size(icon_size + insets.width(), icon_size + insets.height());
}

constexpr int kBadgeHeight = 10;
constexpr int kBadgeMinWidth = 10;
constexpr int kBadgeHorizontalPadding = 2;
// Brave caps its counter the same way.
constexpr size_t kMaxBadgeChars = 3;

}  // namespace

RippleAdblockButton::RippleAdblockButton(BrowserWindowInterface* browser)
    : views::ImageButton(base::BindRepeating(&RippleAdblockButton::OnPressed,
                                             base::Unretained(this))),
      browser_(browser),
      profile_(browser->GetProfile()) {
  views::ConfigureVectorImageButton(this);
  SetImageModel(STATE_NORMAL,
                ui::ImageModel::FromVectorIcon(kRippleUBlockFilledIcon,
                                               kColorOmniboxActionIcon,
                                               GetAdblockIconSize()));
  SetImageHorizontalAlignment(ALIGN_CENTER);
  SetImageVerticalAlignment(ALIGN_MIDDLE);
  SetPreferredSize(GetAdblockButtonSize());
  views::InstallRoundRectHighlightPathGenerator(
      this, gfx::Insets(),
      GetLayoutConstant(LayoutConstant::kLocationBarChildCornerRadius));
  views::InkDrop::Get(this)->SetVisibleOpacity(kOmniboxOpacitySelected);
  views::InkDrop::Get(this)->SetHighlightOpacity(kOmniboxOpacityHovered);
  views::InkDrop::Get(this)->SetBaseColor(kColorOmniboxText);
  SetFocusBehavior(FocusBehavior::ACCESSIBLE_ONLY);
  GetViewAccessibility().SetName(u"uBlock Origin");

  if (auto* dispatcher =
          extensions::ExtensionActionDispatcher::Get(profile_)) {
    dispatcher_observation_.Observe(dispatcher);
  }
  registry_observation_.Observe(extensions::ExtensionRegistry::Get(profile_));
  browser_->GetTabStripModel()->AddObserver(this);
  UpdateState();
}

RippleAdblockButton::~RippleAdblockButton() {
  browser_->GetTabStripModel()->RemoveObserver(this);
}

void RippleAdblockButton::OnExtensionActionUpdated(
    extensions::ExtensionAction* extension_action,
    content::WebContents* web_contents,
    content::BrowserContext*) {
  if (extension_action->extension_id() != ripple::kUBlockOriginComponentId) {
    return;
  }
  // Only the active tab's count is shown.
  if (web_contents &&
      web_contents != browser_->GetTabStripModel()->GetActiveWebContents()) {
    return;
  }
  UpdateState();
}

void RippleAdblockButton::OnShuttingDown() {
  dispatcher_observation_.Reset();
}

void RippleAdblockButton::OnExtensionLoaded(
    content::BrowserContext*,
    const extensions::Extension* extension) {
  if (extension->id() == ripple::kUBlockOriginComponentId) {
    UpdateState();
  }
}

void RippleAdblockButton::OnExtensionUnloaded(
    content::BrowserContext*,
    const extensions::Extension* extension,
    extensions::UnloadedExtensionReason) {
  if (extension->id() == ripple::kUBlockOriginComponentId) {
    UpdateState();
  }
}

void RippleAdblockButton::OnTabStripModelChanged(
    TabStripModel*,
    const TabStripModelChange&,
    const TabStripSelectionChange& selection) {
  if (selection.active_tab_changed()) {
    UpdateState();
  }
}

void RippleAdblockButton::PaintButtonContents(gfx::Canvas* canvas) {
  views::ImageButton::PaintButtonContents(canvas);
  if (badge_text_.empty() || !GetColorProvider()) {
    return;
  }
  // A small counter pill on the lower right of the shield, in the icon color
  // with the location bar color as text, so it follows the theme too.
  const ui::ColorProvider* colors = GetColorProvider();
  const gfx::FontList font = gfx::FontList().DeriveWithSizeDelta(-4);
  const std::u16string text = base::UTF8ToUTF16(badge_text_);
  const int text_width = gfx::Canvas::GetStringWidth(text, font);
  const int badge_width =
      std::max(kBadgeMinWidth, text_width + 2 * kBadgeHorizontalPadding);
  const gfx::Rect badge(width() - badge_width - 2, height() - kBadgeHeight - 2,
                        badge_width, kBadgeHeight);
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(colors->GetColor(kColorOmniboxActionIcon));
  canvas->DrawRoundRect(gfx::RectF(badge), kBadgeHeight / 2.0f, flags);
  canvas->DrawStringRectWithFlags(
      text, font, colors->GetColor(kColorLocationBarBackground), badge,
      gfx::Canvas::TEXT_ALIGN_CENTER);
}

void RippleAdblockButton::OnThemeChanged() {
  views::ImageButton::OnThemeChanged();
  SchedulePaint();
}

void RippleAdblockButton::OnPressed() {
  const extensions::Extension* extension = GetExtension();
  extensions::ExtensionAction* action = GetAction();
  const int tab_id = GetActiveTabId();
  if (!extension || !action || tab_id < 0 || !action->HasPopup(tab_id)) {
    return;
  }
  std::unique_ptr<extensions::ExtensionViewHost> host =
      extensions::ExtensionViewHostFactory::CreatePopupHost(
          *extension, action->GetPopupUrl(tab_id), browser_);
  if (!host) {
    return;
  }
  ExtensionPopup::ShowPopup(browser_, std::move(host), views::BubbleAnchor(this),
                            views::BubbleBorder::TOP_RIGHT,
                            PopupShowAction::kShow, base::DoNothing());
}

const extensions::Extension* RippleAdblockButton::GetExtension() const {
  return extensions::ExtensionRegistry::Get(profile_)
      ->enabled_extensions()
      .GetByID(ripple::kUBlockOriginComponentId);
}

extensions::ExtensionAction* RippleAdblockButton::GetAction() const {
  const extensions::Extension* extension = GetExtension();
  if (!extension) {
    return nullptr;
  }
  return extensions::ExtensionActionManager::Get(profile_)->GetExtensionAction(
      *extension);
}

int RippleAdblockButton::GetActiveTabId() const {
  content::WebContents* contents =
      browser_->GetTabStripModel()->GetActiveWebContents();
  return contents ? sessions::SessionTabHelper::IdForTab(contents).id() : -1;
}

void RippleAdblockButton::UpdateState() {
  extensions::ExtensionAction* action = GetAction();
  SetVisible(action != nullptr);
  const int tab_id = GetActiveTabId();
  std::string badge;
  bool shield_off = false;
  if (action && tab_id >= 0) {
    badge = action->GetDisplayBadgeText(tab_id);
    if (badge.size() > kMaxBadgeChars) {
      badge = badge.substr(0, kMaxBadgeChars);
    }
    const std::string action_title = action->GetTitle(tab_id);
    shield_off = action_title.find("(off)") != std::string::npos ||
                 action_title.ends_with("off");
  }
  SetImageModel(STATE_NORMAL,
                ui::ImageModel::FromVectorIcon(
                    shield_off ? kRippleUBlockIcon : kRippleUBlockFilledIcon,
                    kColorOmniboxActionIcon, GetAdblockIconSize()));
  if (badge != badge_text_) {
    badge_text_ = std::move(badge);
    SchedulePaint();
  }
  const std::u16string tooltip =
      shield_off
          ? u"uBlock Origin (off on this page)"
          : (badge_text_.empty()
                 ? u"uBlock Origin"
                 : base::StrCat({u"uBlock Origin: ",
                                 base::UTF8ToUTF16(badge_text_),
                                 u" blocked on this page"}));
  SetTooltipText(tooltip);
  // Visibility changes resize the omnibox decorations.
  if (parent()) {
    parent()->InvalidateLayout();
  }
}

BEGIN_METADATA(RippleAdblockButton)
END_METADATA

views::View* MaybeAddAdblockButton(views::View* location_bar,
                                   BrowserWindowInterface* browser) {
  if (!base::FeatureList::IsEnabled(kRippleOmniboxAdblock) || !browser ||
      browser->GetType() != BrowserWindowInterface::TYPE_NORMAL) {
    return nullptr;
  }
  return location_bar->AddChildView(
      std::make_unique<RippleAdblockButton>(browser));
}

}  // namespace ripple
