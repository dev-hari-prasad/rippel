// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_folders_section_view.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/cancelable_task_tracker.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/favicon/favicon_service_factory.h"
#include "chrome/browser/lifetime/browser_shutdown.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ripple/sidebar/ripple_press_animation.h"
#include "chrome/browser/ripple/sidebar/ripple_sidebar_features.h"
#include "chrome/browser/ripple/sidebar/ripple_space_icons.h"
#include "chrome/browser/ripple/sidebar/ripple_spaces_model.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/tabs/split_tab_metrics.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/ui_features.h"
#include "components/favicon/core/favicon_service.h"
#include "components/favicon_base/favicon_types.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/prefs/pref_service.h"
#include "components/split_tabs/split_tab_id.h"
#include "components/split_tabs/split_tab_visual_data.h"
#include "components/tabs/public/split_tab_data.h"
#include "components/tabs/public/tab_group.h"
#include "components/tabs/public/tab_interface.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/base/window_open_disposition.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "third_party/skia/include/core/SkM44.h"
#include "third_party/skia/include/core/SkMatrix.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/flex_layout_view.h"
#include "ui/views/metrics.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace ripple {

namespace {

int FolderRowHeight() {
  return GetLayoutConstant(LayoutConstant::kVerticalTabHeight);
}
constexpr int kIconSize = 16;
constexpr int kIconLabelGap = 8;
constexpr int kBoxInnerPad = 4;
constexpr float kBoxCornerRadius = 10.0f;
constexpr int kRowCornerRadius = 10;
constexpr int kSwatchSize = 22;
constexpr int kDividerHeight = 1;
constexpr base::TimeDelta kFolderAnimDuration = base::Milliseconds(240);

// Color palette matching Ripple Spaces (first entry = default neutral grey).
constexpr SkColor kFolderPalette[] = {
    SK_ColorTRANSPARENT,              // neutral grey
    SkColorSetRGB(0xE8, 0x8A, 0x8A),  // coral
    SkColorSetRGB(0xF0, 0xB4, 0x6A),  // amber
    SkColorSetRGB(0x7C, 0xC9, 0x8F),  // mint
    SkColorSetRGB(0x5E, 0xC4, 0xC0),  // teal
    SkColorSetRGB(0x6F, 0xB5, 0xE8),  // sky
    SkColorSetRGB(0x8B, 0x7F, 0xE8),  // violet
    SkColorSetRGB(0xE8, 0x8A, 0xC9),  // pink
};

constexpr int kCmdRenameColor = 1;
constexpr int kCmdAddCurrentTab = 2;
constexpr int kCmdNewTabInFolder = 3;
constexpr int kCmdToggleCollapse = 4;
constexpr int kCmdUnloadAllTabs = 5;
constexpr int kCmdUnpackToToday = 6;
constexpr int kCmdMoveUp = 7;
constexpr int kCmdMoveDown = 8;
constexpr int kCmdDeleteFolder = 9;
constexpr int kCmdMoveToSpaceFirst = 100;

constexpr int kItemCmdOpen = 1;
constexpr int kItemCmdUnload = 2;
constexpr int kItemCmdMoveOut = 3;
constexpr int kItemCmdRemove = 4;

constexpr int kDragThresholdDip = 6;

void PaintFolderRowPill(gfx::Canvas* canvas,
                        const ui::ColorProvider* cp,
                        const gfx::Rect& bounds,
                        bool active,
                        bool hovered,
                        bool pressed = false,
                        bool draw_idle_stroke = false) {
  if (!cp || (!active && !hovered && !pressed && !draw_idle_stroke)) {
    return;
  }
  const SkColor bg = cp->GetColor(kColorTabBackgroundActiveFrameActive);
  const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);

  // Adopt Ripple's native vertical tab active/hover pill across all folder rows.
  if (active || hovered || pressed) {
    cc::PaintFlags fill;
    fill.setAntiAlias(true);
    fill.setStyle(cc::PaintFlags::kFill_Style);
    fill.setColor(active ? bg : SkColorSetA(bg, pressed ? 0x8C : 0x6B));
    canvas->DrawRoundRect(gfx::RectF(bounds), kRowCornerRadius, fill);
  }

  cc::PaintFlags stroke;
  stroke.setAntiAlias(true);
  stroke.setStyle(cc::PaintFlags::kStroke_Style);
  stroke.setStrokeWidth(1.0f);
  const U8CPU stroke_alpha =
      active ? 0x2E : ((hovered || pressed) ? 0x1A : 0x14);
  stroke.setColor(SkColorSetA(fg, stroke_alpha));
  gfx::RectF stroke_rect(bounds);
  stroke_rect.Inset(0.5f);
  canvas->DrawRoundRect(stroke_rect, kRowCornerRadius - 0.5f, stroke);
}

std::u16string FormatFolderItemTooltip(const FolderItem& item) {
  const std::u16string title =
      item.title.empty() ? base::UTF8ToUTF16(item.url.host()) : item.title;
  if (!item.url.is_valid()) {
    return title;
  }
  const std::u16string url = base::UTF8ToUTF16(item.url.spec());
  if (title.empty()) {
    return url;
  }
  return title + u"\n" + url;
}

void CloseLiveTabForItem(BrowserWindowInterface* browser,
                         const std::string& item_id) {
  if (!browser) {
    return;
  }
  if (TabStripModel* model = browser->GetTabStripModel()) {
    for (int i = 0; i < model->count(); ++i) {
      tabs::TabInterface* tab = model->GetTabAtIndex(i);
      if (tab && GetWebContentsFolderItemId(tab->GetContents()) == item_id) {
        model->CloseWebContentsAt(i, TabCloseTypes::CLOSE_USER_GESTURE);
        return;
      }
    }
  }
}

void CloseLiveTabsForItems(BrowserWindowInterface* browser,
                           const std::vector<std::string>& item_ids) {
  for (const std::string& item_id : item_ids) {
    CloseLiveTabForItem(browser, item_id);
  }
}

int FindLiveTabIndexForItem(TabStripModel* model, const std::string& item_id) {
  if (!model || item_id.empty()) {
    return TabStripModel::kNoTab;
  }
  for (int i = 0; i < model->count(); ++i) {
    tabs::TabInterface* tab = model->GetTabAtIndex(i);
    if (tab && GetWebContentsFolderItemId(tab->GetContents()) == item_id) {
      return i;
    }
  }
  return TabStripModel::kNoTab;
}

void EnsureSplitCreatedForFolderItems(BrowserWindowInterface* browser,
                                      const std::vector<FolderItem>& items) {
  if (!browser || items.size() < 2) {
    return;
  }
  TabStripModel* model = browser->GetTabStripModel();
  if (!model) {
    return;
  }
  std::vector<int> live_indices;
  live_indices.reserve(items.size());
  for (const FolderItem& item : items) {
    int idx = FindLiveTabIndexForItem(model, item.id);
    if (idx == TabStripModel::kNoTab) {
      return;
    }
    live_indices.push_back(idx);
  }
  // If already in the same split, nothing to do.
  std::optional<split_tabs::SplitTabId> first_split =
      model->GetSplitForTab(live_indices[0]);
  if (first_split.has_value() &&
      model->GetSplitForTab(live_indices[1]) == first_split) {
    return;
  }
  if (first_split.has_value() ||
      model->GetSplitForTab(live_indices[1]).has_value()) {
    return;
  }
  // Keep left/right order matching `items` by placing the second tab directly
  // after the first before creating the split.
  content::WebContents* first_wc = model->GetWebContentsAt(live_indices[0]);
  content::WebContents* second_wc = model->GetWebContentsAt(live_indices[1]);
  if (!first_wc || !second_wc || first_wc == second_wc) {
    return;
  }
  int idx0 = model->GetIndexOfWebContents(first_wc);
  int idx1 = model->GetIndexOfWebContents(second_wc);
  int target_idx1 = idx0 + 1;
  if (idx1 < target_idx1) {
    --target_idx1;
  }
  if (idx1 != target_idx1) {
    model->MoveWebContentsAt(idx1, target_idx1, /*select_after_move=*/false);
  }
  idx0 = model->GetIndexOfWebContents(first_wc);
  idx1 = model->GetIndexOfWebContents(second_wc);
  if (idx0 != TabStripModel::kNoTab && idx1 != TabStripModel::kNoTab &&
      idx0 != idx1) {
    model->AddToNewSplit(
        {idx0, idx1},
        split_tabs::SplitTabVisualData(split_tabs::SplitTabLayout::kSideBySide),
        split_tabs::SplitTabCreatedSource::kBookmarkContextMenu);
  }
}

void MoveFolderItemOutToToday(BrowserWindowInterface* browser,
                              std::string folder_id,
                              std::string item_id,
                              GURL url,
                              base::RepeatingClosure on_tabs_changed) {
  if (!browser) {
    return;
  }
  bool detached_live = false;
  if (TabStripModel* model = browser->GetTabStripModel()) {
    for (int i = 0; i < model->count(); ++i) {
      tabs::TabInterface* tab = model->GetTabAtIndex(i);
      if (tab && GetWebContentsFolderItemId(tab->GetContents()) == item_id) {
        SetWebContentsFolderItemId(tab->GetContents(), std::string());
        model->ActivateTabAt(i);
        detached_live = true;
        break;
      }
    }
  }
  if (!detached_live && url.is_valid()) {
    browser->OpenURL(
        content::OpenURLParams(url, content::Referrer(),
                               WindowOpenDisposition::kNewForegroundTab,
                               ui::PAGE_TRANSITION_AUTO_BOOKMARK, false),
        /*navigation_handle_callback=*/{});
  }
  RemoveItemFromFolder(browser->GetProfile()->GetPrefs(), folder_id, item_id);
  if (on_tabs_changed) {
    on_tabs_changed.Run();
  }
}

void MoveFolderSplitOutToToday(BrowserWindowInterface* browser,
                               std::string folder_id,
                               std::vector<FolderItem> items,
                               base::RepeatingClosure on_tabs_changed) {
  if (!browser || items.empty()) {
    return;
  }
  TabStripModel* model = browser->GetTabStripModel();
  std::vector<content::WebContents*> detached_wcs;
  detached_wcs.reserve(items.size());
  for (const FolderItem& item : items) {
    int idx = FindLiveTabIndexForItem(model, item.id);
    if (idx != TabStripModel::kNoTab) {
      content::WebContents* wc = model->GetWebContentsAt(idx);
      SetWebContentsFolderItemId(wc, std::string());
      detached_wcs.push_back(wc);
    } else if (item.url.is_valid()) {
      content::WebContents* opened = browser->OpenURL(
          content::OpenURLParams(item.url, content::Referrer(),
                                 WindowOpenDisposition::kNewBackgroundTab,
                                 ui::PAGE_TRANSITION_AUTO_BOOKMARK, false),
          /*navigation_handle_callback=*/{});
      if (opened) {
        detached_wcs.push_back(opened);
      }
    }
  }
  if (model && detached_wcs.size() >= 2) {
    int idx0 = model->GetIndexOfWebContents(detached_wcs[0]);
    int idx1 = model->GetIndexOfWebContents(detached_wcs[1]);
    if (idx0 != TabStripModel::kNoTab && idx1 != TabStripModel::kNoTab &&
        idx0 != idx1 && !model->GetSplitForTab(idx0).has_value() &&
        !model->GetSplitForTab(idx1).has_value()) {
      int target_idx1 = idx0 + 1;
      if (idx1 < target_idx1) {
        --target_idx1;
      }
      if (idx1 != target_idx1) {
        model->MoveWebContentsAt(idx1, target_idx1,
                                 /*select_after_move=*/false);
      }
      idx0 = model->GetIndexOfWebContents(detached_wcs[0]);
      idx1 = model->GetIndexOfWebContents(detached_wcs[1]);
      if (idx0 != TabStripModel::kNoTab && idx1 != TabStripModel::kNoTab &&
          idx0 != idx1) {
        model->AddToNewSplit(
            {idx0, idx1},
            split_tabs::SplitTabVisualData(
                split_tabs::SplitTabLayout::kSideBySide),
            split_tabs::SplitTabCreatedSource::kBookmarkContextMenu);
      }
    }
  }
  if (model && !detached_wcs.empty()) {
    int activate_idx = model->GetIndexOfWebContents(detached_wcs[0]);
    if (activate_idx != TabStripModel::kNoTab) {
      model->ActivateTabAt(activate_idx);
    }
  }
  PrefService* prefs = browser->GetProfile()->GetPrefs();
  std::vector<std::string> item_ids;
  item_ids.reserve(items.size());
  for (const FolderItem& item : items) {
    item_ids.push_back(item.id);
  }
  RemoveItemsFromFolder(prefs, folder_id, item_ids);
  if (on_tabs_changed) {
    on_tabs_changed.Run();
  }
}

std::string ActiveSpaceIdFor(BrowserWindowInterface* browser) {
  if (auto* state = RippleSpaceState::From(browser)) {
    return state->active_space_id();
  }
  return kHomeSpaceId;
}

void OpenOrSwitchToFolderItem(BrowserWindowInterface* browser,
                              const std::string& item_id,
                              const GURL& url,
                              const base::RepeatingClosure& on_tabs_changed) {
  if (!browser || !url.is_valid()) {
    return;
  }
  TabStripModel* model = browser->GetTabStripModel();
  if (model) {
    // Only match the live tab owned by THIS exact folder item, so a separate
    // copy of the same site in the main tab list stays completely independent.
    for (int i = 0; i < model->count(); ++i) {
      tabs::TabInterface* tab = model->GetTabAtIndex(i);
      if (!tab) {
        continue;
      }
      if (GetWebContentsFolderItemId(tab->GetContents()) == item_id) {
        model->ActivateTabAt(i);
        return;
      }
    }
  }
  content::WebContents* opened = browser->OpenURL(
      content::OpenURLParams(url, content::Referrer(),
                             WindowOpenDisposition::kNewForegroundTab,
                             ui::PAGE_TRANSITION_AUTO_BOOKMARK, false),
      /*navigation_handle_callback=*/{});
  if (opened) {
    SetWebContentsFolderItemId(opened, item_id);
    if (on_tabs_changed) {
      on_tabs_changed.Run();
    }
  }
}

void OpenOrSwitchToFolderSplit(BrowserWindowInterface* browser,
                               const std::vector<FolderItem>& items,
                               const std::string& clicked_item_id,
                               const base::RepeatingClosure& on_tabs_changed) {
  if (!browser || items.empty()) {
    return;
  }
  TabStripModel* model = browser->GetTabStripModel();
  bool opened_any = false;
  for (const FolderItem& item : items) {
    if (FindLiveTabIndexForItem(model, item.id) == TabStripModel::kNoTab &&
        item.url.is_valid()) {
      content::WebContents* opened = browser->OpenURL(
          content::OpenURLParams(item.url, content::Referrer(),
                                 WindowOpenDisposition::kNewBackgroundTab,
                                 ui::PAGE_TRANSITION_AUTO_BOOKMARK, false),
          /*navigation_handle_callback=*/{});
      if (opened) {
        SetWebContentsFolderItemId(opened, item.id);
        opened_any = true;
      }
    }
  }
  EnsureSplitCreatedForFolderItems(browser, items);
  if (model) {
    int target_idx = FindLiveTabIndexForItem(model, clicked_item_id);
    if (target_idx == TabStripModel::kNoTab) {
      target_idx = FindLiveTabIndexForItem(model, items[0].id);
    }
    if (target_idx != TabStripModel::kNoTab) {
      model->ActivateTabAt(target_idx);
    }
  }
  if (opened_any && on_tabs_changed) {
    on_tabs_changed.Run();
  }
}

bool SameStructureIgnoringCollapsed(const std::vector<Folder>& a,
                                    const std::vector<Folder>& b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i].id != b[i].id || a[i].name != b[i].name ||
        a[i].color != b[i].color || a[i].items.size() != b[i].items.size()) {
      return false;
    }
    for (size_t j = 0; j < a[i].items.size(); ++j) {
      if (a[i].items[j].id != b[i].items[j].id ||
          a[i].items[j].url != b[i].items[j].url ||
          a[i].items[j].title != b[i].items[j].title ||
          a[i].items[j].group_id != b[i].items[j].group_id ||
          a[i].items[j].group_title != b[i].items[j].group_title ||
          a[i].items[j].group_color != b[i].items[j].group_color ||
          a[i].items[j].split_id != b[i].items[j].split_id) {
        return false;
      }
    }
  }
  return true;
}

// 1px hairline separator between the Folders section and the ungrouped tab
// list (rendered only when at least one folder exists).
class FolderSectionDivider : public views::View {
  METADATA_HEADER(FolderSectionDivider, views::View)

 public:
  FolderSectionDivider() = default;

  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    const int width =
        available_size.width().is_bounded() ? available_size.width().value() : 0;
    return gfx::Size(width, kDividerHeight);
  }

  void OnPaint(gfx::Canvas* canvas) override {
    views::View::OnPaint(canvas);
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
      if (width() > 4) {
        canvas->FillRect(gfx::Rect(2, height() / 2, width() - 4, 1),
                         SkColorSetA(fg, 0x22));
      }
    }
  }
};

BEGIN_METADATA(FolderSectionDivider)
END_METADATA

std::u16string FolderPaletteColorName(SkColor color) {
  if (color == SK_ColorTRANSPARENT) {
    return u"Default";
  }
  if (color == SkColorSetRGB(0xE8, 0x8A, 0x8A)) {
    return u"Coral";
  }
  if (color == SkColorSetRGB(0xF0, 0xB4, 0x6A)) {
    return u"Amber";
  }
  if (color == SkColorSetRGB(0x7C, 0xC9, 0x8F)) {
    return u"Mint";
  }
  if (color == SkColorSetRGB(0x5E, 0xC4, 0xC0)) {
    return u"Teal";
  }
  if (color == SkColorSetRGB(0x6F, 0xB5, 0xE8)) {
    return u"Sky";
  }
  if (color == SkColorSetRGB(0x8B, 0x7F, 0xE8)) {
    return u"Violet";
  }
  if (color == SkColorSetRGB(0xE8, 0x8A, 0xC9)) {
    return u"Pink";
  }
  return u"Custom color";
}

// Color swatch dot for the New/Edit Folder dialog.
class FolderColorSwatch : public views::Button {
  METADATA_HEADER(FolderColorSwatch, views::Button)

 public:
  FolderColorSwatch(SkColor color, PressedCallback callback)
      : views::Button(std::move(callback)), color_(color) {
    SetPreferredSize(gfx::Size(kSwatchSize, kSwatchSize));
    SetFocusBehavior(FocusBehavior::ALWAYS);
    views::InstallCircleHighlightPathGenerator(this);
    const std::u16string name = FolderPaletteColorName(color_);
    SetTooltipText(name);
    GetViewAccessibility().SetRole(ax::mojom::Role::kRadioButton);
    GetViewAccessibility().SetName(name);
    GetViewAccessibility().SetCheckedState(ax::mojom::CheckedState::kFalse);
  }

  void SetSelected(bool selected) {
    if (selected_ != selected) {
      selected_ = selected;
      GetViewAccessibility().SetCheckedState(
          selected_ ? ax::mojom::CheckedState::kTrue
                    : ax::mojom::CheckedState::kFalse);
      SchedulePaint();
    }
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const gfx::RectF bounds(GetLocalBounds());
    const gfx::PointF center = bounds.CenterPoint();
    const SkColor dot_color =
        color_ == SK_ColorTRANSPARENT
            ? cp->GetColor(kColorTabForegroundInactiveFrameActive)
            : color_;

    cc::PaintFlags fill;
    fill.setAntiAlias(true);
    fill.setColor(dot_color);
    canvas->DrawCircle(center, selected_ ? 7.0f : 8.0f, fill);

    if (selected_) {
      cc::PaintFlags ring;
      ring.setAntiAlias(true);
      ring.setStyle(cc::PaintFlags::kStroke_Style);
      ring.setStrokeWidth(1.5f);
      ring.setColor(cp->GetColor(ui::kColorDialogForeground));
      canvas->DrawCircle(center, 10.0f, ring);
    }
  }

 private:
  SkColor color_;
  bool selected_ = false;
};

BEGIN_METADATA(FolderColorSwatch)
END_METADATA

// Animated two-layer folder icon:
// - Closed: crisp back flap + front pocket stacked neatly.
// - Open (when expanded, or on hover in the New/Edit Folder dialog): back flap
//   skews +16deg, front pocket skews -16deg.
class ZenFolderIconView : public views::View, public gfx::AnimationDelegate {
  METADATA_HEADER(ZenFolderIconView, views::View)

 public:
  explicit ZenFolderIconView(SkColor folder_color, float initial_open_progress)
      : folder_color_(folder_color),
        open_progress_(initial_open_progress),
        hover_animation_(this) {
    SetCanProcessEventsWithinSubtree(false);
    SetPreferredSize(gfx::Size(24, 20));
    hover_animation_.SetSlideDuration(base::Milliseconds(160));
    hover_animation_.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
  }

  void EnableHoverOpen() {
    hover_open_enabled_ = true;
    SetCanProcessEventsWithinSubtree(true);
  }

  void SetFolderColor(SkColor color) {
    if (folder_color_ == color) {
      return;
    }
    folder_color_ = color;
    SchedulePaint();
  }

  void SetOpenProgress(float progress) {
    if (std::abs(open_progress_ - progress) < 0.001f) {
      return;
    }
    open_progress_ = progress;
    SchedulePaint();
  }

  void SetHasActive(bool has_active) {
    if (has_active_ == has_active) {
      return;
    }
    has_active_ = has_active;
    SchedulePaint();
  }

  void OnMouseEntered(const ui::MouseEvent& event) override {
    if (hover_open_enabled_) {
      hover_animation_.Show();
    }
  }

  void OnMouseExited(const ui::MouseEvent& event) override {
    if (hover_open_enabled_) {
      hover_animation_.Hide();
    }
  }

  void AnimationProgressed(const gfx::Animation* animation) override {
    if (hover_open_enabled_) {
      SetOpenProgress(static_cast<float>(animation->GetCurrentValue()));
    }
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
    const bool is_grey = folder_color_ == SK_ColorTRANSPARENT;
    const SkColor accent = is_grey ? fg : folder_color_;
    const SkColor back_fill = SkColorSetA(accent, is_grey ? 0x38 : 0x70);
    const SkColor front_fill = SkColorSetA(accent, is_grey ? 0x58 : 0xA8);
    const SkColor stroke_color = SkColorSetA(accent, is_grey ? 0xB8 : 0xE6);

    const float p = std::clamp(open_progress_, 0.0f, 1.0f);
    const float skew = 0.2867f * p;
    const float scale = 1.0f - 0.15f * p;
    const float cx = width() * 0.5f;
    const float cy = height() * 0.5f;

    // 1. Back folder flap.
    {
      canvas->Save();
      SkMatrix m;
      m.setTranslate(cx - 1.6f * p, cy + 1.0f * p);
      m.preScale(scale, scale);
      m.preSkew(skew, 0.0f);
      m.preTranslate(-cx, -cy);
      canvas->sk_canvas()->concat(SkM44(m));

      SkPathBuilder back_builder;
      back_builder.moveTo(5.5f, 4.0f);
      back_builder.lineTo(10.0f, 4.0f);
      back_builder.lineTo(11.8f, 5.8f);
      back_builder.lineTo(18.5f, 5.8f);
      back_builder.quadTo(20.0f, 5.8f, 20.0f, 7.3f);
      back_builder.lineTo(20.0f, 15.2f);
      back_builder.quadTo(20.0f, 16.7f, 18.5f, 16.7f);
      back_builder.lineTo(5.5f, 16.7f);
      back_builder.quadTo(4.0f, 16.7f, 4.0f, 15.2f);
      back_builder.lineTo(4.0f, 5.5f);
      back_builder.quadTo(4.0f, 4.0f, 5.5f, 4.0f);
      back_builder.close();
      const SkPath back = back_builder.detach();

      cc::PaintFlags fill;
      fill.setAntiAlias(true);
      fill.setStyle(cc::PaintFlags::kFill_Style);
      fill.setColor(back_fill);
      canvas->DrawPath(back, fill);

      cc::PaintFlags stroke;
      stroke.setAntiAlias(true);
      stroke.setStyle(cc::PaintFlags::kStroke_Style);
      stroke.setStrokeWidth(1.2f);
      stroke.setColor(stroke_color);
      canvas->DrawPath(back, stroke);
      canvas->Restore();
    }

    // 2. Front folder pocket.
    {
      canvas->Save();
      SkMatrix m;
      m.setTranslate(cx + 2.2f * p, cy + 1.0f * p);
      m.preScale(scale, scale);
      m.preSkew(-skew, 0.0f);
      m.preTranslate(-cx, -cy);
      canvas->sk_canvas()->concat(SkM44(m));

      const gfx::RectF front_rect(4.0f, 7.2f, 16.0f, 9.5f);
      cc::PaintFlags fill;
      fill.setAntiAlias(true);
      fill.setStyle(cc::PaintFlags::kFill_Style);
      fill.setColor(front_fill);
      canvas->DrawRoundRect(front_rect, 2.2f, fill);

      cc::PaintFlags stroke;
      stroke.setAntiAlias(true);
      stroke.setStyle(cc::PaintFlags::kStroke_Style);
      stroke.setStrokeWidth(1.2f);
      stroke.setColor(stroke_color);
      canvas->DrawRoundRect(front_rect, 2.2f, stroke);

      if (has_active_ && p < 0.6f) {
        cc::PaintFlags dots;
        dots.setAntiAlias(true);
        dots.setColor(SkColorSetA(
            stroke_color,
            base::ClampRound<U8CPU>(255.0f * (1.0f - p / 0.6f))));
        canvas->DrawCircle(gfx::PointF(8.5f, 12.0f), 1.1f, dots);
        canvas->DrawCircle(gfx::PointF(12.0f, 12.0f), 1.1f, dots);
        canvas->DrawCircle(gfx::PointF(15.5f, 12.0f), 1.1f, dots);
      }
      canvas->Restore();
    }
  }

 private:
  SkColor folder_color_;
  float open_progress_ = 0.0f;
  bool has_active_ = false;
  bool hover_open_enabled_ = false;
  gfx::SlideAnimation hover_animation_;
};

BEGIN_METADATA(ZenFolderIconView)
END_METADATA

// Clean New/Edit Folder bubble contents (Name + Color dots only).
class FolderEditorContent : public views::View,
                            public views::TextfieldController {
  METADATA_HEADER(FolderEditorContent, views::View)

 public:
  FolderEditorContent(views::BubbleDialogDelegate* delegate,
                      BrowserWindowInterface* browser,
                      std::optional<Folder> existing)
      : delegate_(delegate),
        browser_(browser),
        existing_(std::move(existing)),
        selected_color_(existing_ ? existing_->color : SK_ColorTRANSPARENT) {
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical, gfx::Insets(), 12));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);

    auto* top_row = AddChildView(std::make_unique<views::BoxLayoutView>());
    top_row->SetOrientation(views::BoxLayout::Orientation::kHorizontal);
    top_row->SetCrossAxisAlignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    top_row->SetBetweenChildSpacing(10);

    preview_icon_ = top_row->AddChildView(
        std::make_unique<ZenFolderIconView>(selected_color_, 0.0f));
    preview_icon_->EnableHoverOpen();
    preview_icon_->SetPreferredSize(gfx::Size(28, 24));

    name_field_ = top_row->AddChildView(std::make_unique<views::Textfield>());
    name_field_->SetPlaceholderText(u"Name your folder");
    name_field_->SetDefaultWidthInChars(22);
    name_field_->set_controller(this);
    if (existing_) {
      name_field_->SetText(existing_->name);
    }
    top_row->SetFlexForView(name_field_, 1);

    auto* color_row = AddChildView(std::make_unique<views::BoxLayoutView>());
    color_row->SetOrientation(views::BoxLayout::Orientation::kHorizontal);
    color_row->SetCrossAxisAlignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    color_row->SetBetweenChildSpacing(6);

    for (SkColor color : kFolderPalette) {
      auto* swatch = color_row->AddChildView(std::make_unique<FolderColorSwatch>(
          color, base::BindRepeating(&FolderEditorContent::SelectColor,
                                     base::Unretained(this), color)));
      swatch->SetSelected(color == selected_color_);
      swatches_.push_back({color, swatch});
    }
  }

  views::View* name_field() const { return name_field_; }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    UpdatePreview();
  }

  bool HandleKeyEvent(views::Textfield* sender,
                      const ui::KeyEvent& key_event) override {
    if (key_event.type() == ui::EventType::kKeyPressed &&
        key_event.key_code() == ui::VKEY_RETURN) {
      if (delegate_) {
        delegate_->AcceptDialog();
      }
      return true;
    }
    return false;
  }

  void Commit() {
    if (!browser_) {
      return;
    }
    PrefService* prefs = browser_->GetProfile()->GetPrefs();
    std::u16string name = std::u16string(
        base::TrimWhitespace(name_field_->GetText(), base::TRIM_ALL));
    if (name.empty()) {
      name = u"Untitled Folder";
    }
    if (existing_) {
      UpdateFolder(prefs, existing_->id, std::move(name), selected_color_);
    } else {
      CreateFolder(prefs, ActiveSpaceIdFor(browser_), std::move(name),
                   selected_color_);
    }
  }

 private:
  void SelectColor(SkColor color) {
    selected_color_ = color;
    for (auto& entry : swatches_) {
      entry.second->SetSelected(entry.first == color);
    }
    UpdatePreview();
  }

  void UpdatePreview() {
    if (preview_icon_) {
      preview_icon_->SetFolderColor(selected_color_);
    }
  }

  raw_ptr<views::BubbleDialogDelegate> delegate_;
  raw_ptr<BrowserWindowInterface> browser_;
  std::optional<Folder> existing_;
  SkColor selected_color_;
  raw_ptr<ZenFolderIconView> preview_icon_ = nullptr;
  raw_ptr<views::Textfield> name_field_ = nullptr;
  std::vector<std::pair<SkColor, raw_ptr<FolderColorSwatch>>> swatches_;
};

BEGIN_METADATA(FolderEditorContent)
END_METADATA

// Single saved tab item row inside an expanded folder card.
// Matches Zen's folder item UX:
// - Live/loaded tab shows `-` (unload/close live tab, keep in folder) on hover
// - Unloaded saved item shows dimmed text and `×` (remove from folder) on hover
// - Drag vertically to reorder within folder, drag onto another folder to move,
//   or drag outside folders to move back out into Today tabs.
class FolderItemRow : public views::View,
                      public views::ContextMenuController,
                      public ui::SimpleMenuModel::Delegate {
  METADATA_HEADER(FolderItemRow, views::View)

 public:
  FolderItemRow(BrowserWindowInterface* browser,
                RippleFoldersSectionView* section,
                std::string folder_id,
                FolderItem item,
                base::RepeatingClosure on_tabs_changed)
      : browser_(browser),
        section_(section),
        folder_id_(std::move(folder_id)),
        item_(std::move(item)),
        on_tabs_changed_(std::move(on_tabs_changed)) {
    SetNotifyEnterExitOnChild(true);
    SetFocusBehavior(FocusBehavior::ALWAYS);
    views::FocusRing::Install(this);
    views::InstallRoundRectHighlightPathGenerator(
        this, gfx::Insets(),
        GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius));
    set_context_menu_controller(this);
    const int left_pad = item_.group_id.empty() ? 8 : 18;
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::TLBR(0, left_pad, 0, 6), kIconLabelGap));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    icon_ = AddChildView(std::make_unique<views::ImageView>());
    icon_->SetImageSize(gfx::Size(kIconSize, kIconSize));
    icon_->SetCanProcessEventsWithinSubtree(false);

    std::u16string display_title =
        item_.title.empty() ? base::UTF8ToUTF16(item_.url.host()) : item_.title;
    GetViewAccessibility().SetRole(ax::mojom::Role::kTreeItem);
    GetViewAccessibility().SetName(display_title);
    label_ = AddChildView(std::make_unique<views::Label>(display_title));
    label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    label_->SetElideBehavior(gfx::FADE_TAIL);
    label_->SetAutoColorReadabilityEnabled(false);
    label_->SetSubpixelRenderingEnabled(false);
    label_->SetCanProcessEventsWithinSubtree(false);
    layout->SetFlexForView(label_, 1);

    const int close_icon_size =
        GetLayoutConstant(LayoutConstant::kTabCloseButtonSize);
    action_btn_ = AddChildView(views::CreateVectorImageButtonWithNativeTheme(
        base::BindRepeating(&FolderItemRow::ActionButtonPressed,
                            base::Unretained(this)),
        kCloseWeight500CustomIcon, close_icon_size,
        kColorTabForegroundInactiveFrameActive,
        kColorTabForegroundInactiveFrameActive,
        kColorTabForegroundActiveFrameActive));
    action_btn_->SetPreferredSize(gfx::Size(18, 18));
    action_btn_->SetFocusBehavior(FocusBehavior::ALWAYS);
    action_btn_->SetTooltipText(u"Remove from folder");
    action_btn_->GetViewAccessibility().SetName(u"Remove from folder");
    views::InstallRoundRectHighlightPathGenerator(action_btn_, gfx::Insets(),
                                                  4);
    action_btn_->SetVisible(false);

    LoadFavicon();
  }

  const std::string& item_id() const { return item_.id; }

  void SetLiveState(bool active, bool open) {
    if (is_active_ == active && is_open_ == open) {
      return;
    }
    is_active_ = active;
    is_open_ = open;
    UpdateActionButtonIcon();
    UpdateTextAndHover();
    SchedulePaint();
  }

  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    const int width =
        available_size.width().is_bounded() ? available_size.width().value() : 0;
    return gfx::Size(width, FolderRowHeight());
  }

  std::u16string GetRenderedTooltipText(const gfx::Point& p) const override {
    return FormatFolderItemTooltip(item_);
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    if (!has_favicon_) {
      const SkColor fg = cp->GetColor(kColorTabForegroundInactiveFrameActive);
      icon_->SetImage(ui::ImageModel::FromVectorIcon(
          kGlobeIcon, SkColorSetA(fg, 0xCC), kIconSize));
    }
    UpdateActionButtonIcon();
    UpdateTextAndHover();
    SchedulePaint();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    PaintFolderRowPill(canvas, GetColorProvider(), GetLocalBounds(), is_active_,
                       IsMouseHovered());
    if (!item_.group_id.empty()) {
      const ui::ColorProvider* cp = GetColorProvider();
      const SkColor line_color =
          item_.group_color != SK_ColorTRANSPARENT
              ? item_.group_color
              : (cp ? cp->GetColor(kColorTabForegroundInactiveFrameActive)
                    : SK_ColorTRANSPARENT);
      canvas->FillRect(gfx::Rect(10, 2, 2, std::max(0, height() - 4)),
                       SkColorSetA(line_color, 0xCC));
    }
    views::View::OnPaint(canvas);
  }

  void OnMouseEntered(const ui::MouseEvent& event) override {
    UpdateTextAndHover();
    SchedulePaint();
  }
  void OnMouseExited(const ui::MouseEvent& event) override {
    UpdateTextAndHover();
    SchedulePaint();
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (event.IsLeftMouseButton()) {
      press_location_ = event.location();
      dragging_ = false;
      ApplyZenPressScale(this, true, 0.985f);
      return true;
    }
    if (event.IsMiddleMouseButton() || event.IsRightMouseButton()) {
      return true;
    }
    return false;
  }

  bool OnMouseDragged(const ui::MouseEvent& event) override {
    if (!event.IsLeftMouseButton()) {
      return false;
    }
    if (!dragging_) {
      const gfx::Vector2d delta = event.location() - press_location_;
      if (std::abs(delta.x()) < kDragThresholdDip &&
          std::abs(delta.y()) < kDragThresholdDip) {
        return true;
      }
      dragging_ = true;
      ApplyZenPressScale(this, false);
    }
    if (section_) {
      gfx::Point screen_pt = event.location();
      views::View::ConvertPointToScreen(this, &screen_pt);
      section_->OnFolderItemDragUpdated(folder_id_, item_.id, screen_pt);
    }
    return true;
  }

  void OnMouseReleased(const ui::MouseEvent& event) override {
    ApplyZenPressScale(this, false);
    if (dragging_) {
      dragging_ = false;
      if (section_) {
        gfx::Point screen_pt = event.location();
        views::View::ConvertPointToScreen(this, &screen_pt);
        section_->OnFolderItemDragEnded(folder_id_, item_.id, item_.url,
                                        screen_pt, /*cancelled=*/false);
      }
      return;
    }
    if (!HitTestPoint(event.location())) {
      return;
    }
    if (event.IsRightMouseButton()) {
      gfx::Point screen_pt = event.location();
      views::View::ConvertPointToScreen(this, &screen_pt);
      ShowContextMenuForView(this, screen_pt,
                             ui::mojom::MenuSourceType::kMouse);
      return;
    }
    if (event.IsMiddleMouseButton()) {
      // Zen behavior: middle-click unloads live tab (keeping item in folder),
      // or removes if already unloaded.
      if (is_open_) {
        CloseLiveTabForItem(browser_, item_.id);
      } else {
        RemoveFromFolder();
      }
      return;
    }
    if (event.IsLeftMouseButton()) {
      OpenOrSwitchToFolderItem(browser_, item_.id, item_.url, on_tabs_changed_);
    }
  }

  void OnMouseCaptureLost() override {
    ApplyZenPressScale(this, false);
    if (dragging_) {
      dragging_ = false;
      if (section_) {
        section_->OnFolderItemDragEnded(folder_id_, item_.id, item_.url,
                                        gfx::Point(), /*cancelled=*/true);
      }
    }
  }

  void OnFocus() override {
    views::View::OnFocus();
    UpdateTextAndHover();
    SchedulePaint();
  }

  void OnBlur() override {
    views::View::OnBlur();
    UpdateTextAndHover();
    SchedulePaint();
  }

  bool OnKeyPressed(const ui::KeyEvent& event) override {
    if (event.key_code() == ui::VKEY_RETURN ||
        event.key_code() == ui::VKEY_SPACE) {
      OpenOrSwitchToFolderItem(browser_, item_.id, item_.url, on_tabs_changed_);
      return true;
    }
    if (event.key_code() == ui::VKEY_DELETE ||
        event.key_code() == ui::VKEY_BACK) {
      RemoveFromFolder();
      return true;
    }
    return false;
  }

  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(
      views::View* source,
      const gfx::Point& point,
      ui::mojom::MenuSourceType source_type) override {
    gfx::Point local_pt = point;
    views::View::ConvertPointFromScreen(this, &local_pt);
    ShowItemMenu(local_pt);
  }

  // ui::SimpleMenuModel::Delegate:
  bool IsCommandIdEnabled(int command_id) const override {
    if (command_id == kItemCmdUnload) {
      return is_open_;
    }
    return true;
  }

  void ExecuteCommand(int command_id, int event_flags) override {
    switch (command_id) {
      case kItemCmdOpen:
        OpenOrSwitchToFolderItem(browser_, item_.id, item_.url,
                                 on_tabs_changed_);
        break;
      case kItemCmdUnload:
        CloseLiveTabForItem(browser_, item_.id);
        break;
      case kItemCmdMoveOut:
        MoveFolderItemOutToToday(browser_, folder_id_, item_.id, item_.url,
                                 on_tabs_changed_);
        break;
      case kItemCmdRemove:
        RemoveFromFolder();
        break;
    }
  }

 private:
  void LoadFavicon() {
    if (!browser_ || !item_.url.is_valid()) {
      return;
    }
    favicon::FaviconService* favicon_service =
        FaviconServiceFactory::GetForProfile(
            browser_->GetProfile(), ServiceAccessType::EXPLICIT_ACCESS);
    if (!favicon_service) {
      return;
    }
    favicon_service->GetFaviconImageForPageURL(
        item_.url,
        base::BindOnce(&FolderItemRow::OnFaviconReady,
                       weak_factory_.GetWeakPtr()),
        &favicon_tracker_);
  }

  void OnFaviconReady(const favicon_base::FaviconImageResult& result) {
    if (!result.image.IsEmpty()) {
      has_favicon_ = true;
      icon_->SetImage(ui::ImageModel::FromImage(result.image));
    }
  }

  void UpdateActionButtonIcon() {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp || !action_btn_) {
      return;
    }
    const int close_icon_size =
        GetLayoutConstant(LayoutConstant::kTabCloseButtonSize);
    const gfx::VectorIcon& icon =
        is_open_ ? kRemoveIcon : kCloseWeight500CustomIcon;
    const SkColor normal = cp->GetColor(kColorTabForegroundInactiveFrameActive);
    const SkColor active = cp->GetColor(kColorTabForegroundActiveFrameActive);
    action_btn_->SetImageModel(
        views::Button::STATE_NORMAL,
        ui::ImageModel::FromVectorIcon(icon, normal, close_icon_size));
    action_btn_->SetImageModel(
        views::Button::STATE_HOVERED,
        ui::ImageModel::FromVectorIcon(icon, active, close_icon_size));
    action_btn_->SetImageModel(
        views::Button::STATE_PRESSED,
        ui::ImageModel::FromVectorIcon(icon, active, close_icon_size));
    const std::u16string action_label =
        is_open_ ? u"Close live tab (keep in folder)" : u"Remove from folder";
    action_btn_->SetTooltipText(action_label);
    action_btn_->GetViewAccessibility().SetName(action_label);
  }

  void UpdateTextAndHover() {
    const bool hovered = IsMouseHovered();
    const bool focused =
        HasFocus() || (action_btn_ && action_btn_->HasFocus());
    action_btn_->SetVisible(hovered || is_active_ || focused);
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      const SkColor base_fg = cp->GetColor(
          (is_active_ || hovered) ? kColorTabForegroundActiveFrameActive
                                  : kColorTabForegroundInactiveFrameActive);
      // Unloaded (saved) folder items sit slightly muted until opened/hovered,
      // matching Zen's pending-tab visual cue.
      const SkColor final_fg =
          (!is_open_ && !is_active_ && !hovered) ? SkColorSetA(base_fg, 0xB8)
                                                 : base_fg;
      label_->SetEnabledColor(final_fg);
    }
  }

  void ActionButtonPressed() {
    if (is_open_) {
      // Zen's `-` unload button closes the live tab while keeping the bookmark
      // saved in the folder.
      CloseLiveTabForItem(browser_, item_.id);
    } else {
      RemoveFromFolder();
    }
  }

  void RemoveFromFolder() {
    if (!browser_) {
      return;
    }
    PrefService* prefs = browser_->GetProfile()->GetPrefs();
    const std::string folder_id = folder_id_;
    const std::string item_id = item_.id;
    CloseLiveTabForItem(browser_, item_id);
    RemoveItemFromFolder(prefs, folder_id, item_id);
  }

  void ShowItemMenu(const gfx::Point& location) {
    gfx::Point screen_pt = location;
    views::View::ConvertPointToScreen(this, &screen_pt);
    item_menu_model_ = std::make_unique<ui::SimpleMenuModel>(this);
    item_menu_model_->AddItem(kItemCmdOpen, u"Open tab");
    if (is_open_) {
      item_menu_model_->AddItem(kItemCmdUnload,
                                u"Close live tab (keep in folder)");
    }
    item_menu_model_->AddItem(kItemCmdMoveOut, u"Move out to Today");
    item_menu_model_->AddSeparator(ui::NORMAL_SEPARATOR);
    item_menu_model_->AddItem(kItemCmdRemove, u"Remove from folder");

    item_menu_runner_ = std::make_unique<views::MenuRunner>(
        item_menu_model_.get(), views::MenuRunner::CONTEXT_MENU);
    item_menu_runner_->RunMenuAt(GetWidget(), nullptr,
                                 gfx::Rect(screen_pt, gfx::Size()),
                                 views::MenuAnchorPosition::kTopLeft,
                                 ui::mojom::MenuSourceType::kMouse);
  }

  raw_ptr<BrowserWindowInterface> browser_;
  raw_ptr<RippleFoldersSectionView> section_;
  std::string folder_id_;
  FolderItem item_;
  base::RepeatingClosure on_tabs_changed_;
  bool is_active_ = false;
  bool is_open_ = false;
  bool has_favicon_ = false;
  bool dragging_ = false;
  gfx::Point press_location_;
  raw_ptr<views::ImageView> icon_ = nullptr;
  raw_ptr<views::Label> label_ = nullptr;
  raw_ptr<views::ImageButton> action_btn_ = nullptr;
  std::unique_ptr<ui::SimpleMenuModel> item_menu_model_;
  std::unique_ptr<views::MenuRunner> item_menu_runner_;
  base::CancelableTaskTracker favicon_tracker_;
  base::WeakPtrFactory<FolderItemRow> weak_factory_{this};
};

BEGIN_METADATA(FolderItemRow)
END_METADATA

// Side-by-side split view row inside an expanded folder card, matching
// SplitTabView's unified pill + 1px center hairline divider in the sidebar.
class FolderSplitRow : public views::View,
                       public ui::SimpleMenuModel::Delegate {
  METADATA_HEADER(FolderSplitRow, views::View)

 public:
  FolderSplitRow(BrowserWindowInterface* browser,
                 RippleFoldersSectionView* section,
                 std::string folder_id,
                 std::vector<FolderItem> items,
                 base::RepeatingClosure on_tabs_changed)
      : browser_(browser),
        section_(section),
        folder_id_(std::move(folder_id)),
        items_(std::move(items)),
        on_tabs_changed_(std::move(on_tabs_changed)) {
    SetNotifyEnterExitOnChild(true);
    for (size_t i = 0; i < items_.size(); ++i) {
      cells_.push_back(AddChildView(std::make_unique<HalfCell>(this, i)));
    }
  }

  size_t item_count() const { return items_.size(); }

  bool UpdateLiveState(const std::string& active_item_id,
                       const std::set<std::string>& open_item_ids) {
    bool any_active = false;
    bool any_open = false;
    for (HalfCell* cell : cells_) {
      const bool active =
          !active_item_id.empty() && cell->item().id == active_item_id;
      const bool open = active || open_item_ids.contains(cell->item().id);
      any_active |= active;
      any_open |= open;
    }
    any_active_ = any_active;
    any_open_ = any_open;
    for (HalfCell* cell : cells_) {
      const bool active =
          !active_item_id.empty() && cell->item().id == active_item_id;
      const bool open = active || open_item_ids.contains(cell->item().id);
      cell->SetLiveState(active, open, any_active_, any_open_);
    }
    SchedulePaint();
    return any_active_;
  }

  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    const int width =
        available_size.width().is_bounded() ? available_size.width().value() : 0;
    return gfx::Size(width, FolderRowHeight());
  }

  void Layout(PassKey) override {
    if (cells_.empty()) {
      return;
    }
    const int left_pad =
        (!items_.empty() && !items_[0].group_id.empty()) ? 10 : 0;
    const int avail_w = std::max(0, width() - left_pad);
    const int h = height();
    const int count = static_cast<int>(cells_.size());
    const int total_gaps = std::max(0, count - 1);
    const int content_w = std::max(0, avail_w - total_gaps);
    int x = left_pad;
    for (int i = 0; i < count; ++i) {
      const int cell_w =
          (i + 1 == count) ? std::max(0, left_pad + avail_w - x)
                           : content_w / count;
      cells_[i]->SetBounds(x, 0, cell_w, h);
      x += cell_w + 1;
    }
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const bool any_hovered = IsAnyCellHovered();
    if (const ui::ColorProvider* cp = GetColorProvider()) {
      PaintFolderRowPill(canvas, cp, GetLocalBounds(), any_active_, any_hovered,
                         /*pressed=*/false, /*draw_idle_stroke=*/true);

      // 1px vertical hairline divider separating the split halves (matching
      // SplitTabView::OnPaint).
      if (cells_.size() >= 2 && height() > 14) {
        const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
        cc::PaintFlags div;
        div.setAntiAlias(true);
        div.setStrokeWidth(1.0f);
        div.setColor(SkColorSetA(fg, any_active_ ? 0x33 : 0x22));
        for (size_t i = 0; i + 1 < cells_.size(); ++i) {
          const float mid_x =
              0.5f * (cells_[i]->bounds().right() + cells_[i + 1]->x());
          canvas->DrawLine(gfx::PointF(mid_x, 7.0f),
                           gfx::PointF(mid_x, static_cast<float>(height()) - 7.0f),
                           div);
        }
      }
    }
    if (!items_.empty() && !items_[0].group_id.empty()) {
      const ui::ColorProvider* cp = GetColorProvider();
      const SkColor line_color =
          items_[0].group_color != SK_ColorTRANSPARENT
              ? items_[0].group_color
              : (cp ? cp->GetColor(kColorTabForegroundInactiveFrameActive)
                    : SK_ColorTRANSPARENT);
      canvas->FillRect(gfx::Rect(10, 2, 2, std::max(0, height() - 4)),
                       SkColorSetA(line_color, 0xCC));
    }
    views::View::OnPaint(canvas);
  }

  void OnMouseEntered(const ui::MouseEvent& event) override {
    OnHoverChanged();
  }
  void OnMouseExited(const ui::MouseEvent& event) override { OnHoverChanged(); }

  // ui::SimpleMenuModel::Delegate:
  bool IsCommandIdEnabled(int command_id) const override {
    if (command_id == kSplitCmdUnload) {
      return any_open_;
    }
    return true;
  }

  void ExecuteCommand(int command_id, int event_flags) override {
    if (!browser_ || items_.empty()) {
      return;
    }
    switch (command_id) {
      case kSplitCmdOpen: {
        const size_t idx = std::min(menu_cell_index_, items_.size() - 1);
        OpenOrSwitchToFolderSplit(browser_, items_, items_[idx].id,
                                  on_tabs_changed_);
        break;
      }
      case kSplitCmdUnload:
        UnloadSplit();
        break;
      case kSplitCmdUnsplit:
        Unsplit();
        break;
      case kSplitCmdMoveOut:
        MoveFolderSplitOutToToday(browser_, folder_id_, items_,
                                  on_tabs_changed_);
        break;
      case kSplitCmdRemoveItem: {
        const size_t idx = std::min(menu_cell_index_, items_.size() - 1);
        RemoveHalf(idx);
        break;
      }
      case kSplitCmdRemoveAll:
        RemoveAll();
        break;
    }
  }

 private:
  static constexpr int kSplitCmdOpen = 1;
  static constexpr int kSplitCmdUnload = 2;
  static constexpr int kSplitCmdUnsplit = 3;
  static constexpr int kSplitCmdMoveOut = 4;
  static constexpr int kSplitCmdRemoveItem = 5;
  static constexpr int kSplitCmdRemoveAll = 6;

  class HalfCell : public views::View, public views::ContextMenuController {
    METADATA_HEADER(HalfCell, views::View)

   public:
    HalfCell(FolderSplitRow* row, size_t index) : row_(row), index_(index) {
      SetNotifyEnterExitOnChild(true);
      SetFocusBehavior(FocusBehavior::ALWAYS);
      views::FocusRing::Install(this);
      views::InstallRoundRectHighlightPathGenerator(
          this, gfx::Insets(),
          GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius));
      set_context_menu_controller(this);
      auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal,
          gfx::Insets::TLBR(0, 8, 0, 4), 6));
      layout->set_cross_axis_alignment(
          views::BoxLayout::CrossAxisAlignment::kCenter);

      icon_ = AddChildView(std::make_unique<views::ImageView>());
      icon_->SetImageSize(gfx::Size(kIconSize, kIconSize));
      icon_->SetCanProcessEventsWithinSubtree(false);

      const FolderItem& item = row_->items_[index_];
      std::u16string display_title =
          item.title.empty() ? base::UTF8ToUTF16(item.url.host()) : item.title;
      GetViewAccessibility().SetRole(ax::mojom::Role::kTreeItem);
      GetViewAccessibility().SetName(display_title);
      label_ = AddChildView(std::make_unique<views::Label>(display_title));
      label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
      label_->SetElideBehavior(gfx::FADE_TAIL);
      label_->SetAutoColorReadabilityEnabled(false);
      label_->SetSubpixelRenderingEnabled(false);
      label_->SetCanProcessEventsWithinSubtree(false);
      layout->SetFlexForView(label_, 1);

      const int close_icon_size =
          GetLayoutConstant(LayoutConstant::kTabCloseButtonSize);
      action_btn_ = AddChildView(views::CreateVectorImageButtonWithNativeTheme(
          base::BindRepeating(&HalfCell::ActionPressed,
                              base::Unretained(this)),
          kCloseWeight500CustomIcon, close_icon_size,
          kColorTabForegroundInactiveFrameActive,
          kColorTabForegroundInactiveFrameActive,
          kColorTabForegroundActiveFrameActive));
      action_btn_->SetPreferredSize(gfx::Size(16, 16));
      action_btn_->SetFocusBehavior(FocusBehavior::ALWAYS);
      action_btn_->SetTooltipText(u"Remove from folder");
      action_btn_->GetViewAccessibility().SetName(u"Remove from folder");
      views::InstallRoundRectHighlightPathGenerator(action_btn_, gfx::Insets(),
                                                    4);
      action_btn_->SetVisible(false);

      LoadFavicon();
    }

    const FolderItem& item() const { return row_->items_[index_]; }

    std::u16string GetRenderedTooltipText(const gfx::Point& p) const override {
      if (!row_ || index_ >= row_->items_.size()) {
        return std::u16string();
      }
      return FormatFolderItemTooltip(row_->items_[index_]);
    }

    void SetLiveState(bool active, bool open, bool any_active, bool any_open) {
      if (is_active_ == active && is_open_ == open &&
          any_active_ == any_active && any_open_ == any_open) {
        return;
      }
      is_active_ = active;
      is_open_ = open;
      any_active_ = any_active;
      any_open_ = any_open;
      UpdateActionButtonIcon();
      UpdateTextAndHover();
    }

    void RefreshVisuals() {
      UpdateActionButtonIcon();
      UpdateTextAndHover();
    }

    void OnThemeChanged() override {
      views::View::OnThemeChanged();
      if (const ui::ColorProvider* cp = GetColorProvider();
          cp && !has_favicon_) {
        const SkColor fg = cp->GetColor(kColorTabForegroundInactiveFrameActive);
        icon_->SetImage(ui::ImageModel::FromVectorIcon(
            kGlobeIcon, SkColorSetA(fg, 0xCC), kIconSize));
      }
      RefreshVisuals();
    }

    void OnMouseEntered(const ui::MouseEvent& event) override {
      row_->OnHoverChanged();
    }
    void OnMouseExited(const ui::MouseEvent& event) override {
      row_->OnHoverChanged();
    }

    bool OnMousePressed(const ui::MouseEvent& event) override {
      if (event.IsLeftMouseButton()) {
        press_location_ = event.location();
        dragging_ = false;
        ApplyZenPressScale(row_, true, 0.985f);
        return true;
      }
      if (event.IsMiddleMouseButton() || event.IsRightMouseButton()) {
        return true;
      }
      return false;
    }

    bool OnMouseDragged(const ui::MouseEvent& event) override {
      if (!event.IsLeftMouseButton()) {
        return false;
      }
      if (!dragging_) {
        const gfx::Vector2d delta = event.location() - press_location_;
        if (std::abs(delta.x()) < kDragThresholdDip &&
            std::abs(delta.y()) < kDragThresholdDip) {
          return true;
        }
        dragging_ = true;
        ApplyZenPressScale(row_, false);
      }
      if (row_->section_ && !row_->items_.empty()) {
        gfx::Point screen_pt = event.location();
        views::View::ConvertPointToScreen(this, &screen_pt);
        row_->section_->OnFolderItemDragUpdated(
            row_->folder_id_, row_->items_[0].id, screen_pt);
      }
      return true;
    }

    void OnMouseReleased(const ui::MouseEvent& event) override {
      ApplyZenPressScale(row_, false);
      if (dragging_) {
        dragging_ = false;
        if (row_->section_ && !row_->items_.empty()) {
          gfx::Point screen_pt = event.location();
          views::View::ConvertPointToScreen(this, &screen_pt);
          row_->section_->OnFolderItemDragEnded(
              row_->folder_id_, row_->items_[0].id, row_->items_[0].url,
              screen_pt, /*cancelled=*/false);
        }
        return;
      }
      if (!HitTestPoint(event.location())) {
        return;
      }
      if (event.IsRightMouseButton()) {
        gfx::Point screen_pt = event.location();
        views::View::ConvertPointToScreen(this, &screen_pt);
        ShowContextMenuForView(this, screen_pt,
                               ui::mojom::MenuSourceType::kMouse);
        return;
      }
      if (event.IsMiddleMouseButton()) {
        if (any_open_) {
          row_->UnloadSplit();
        } else {
          row_->RemoveAll();
        }
        return;
      }
      if (event.IsLeftMouseButton()) {
        OpenOrSwitchToFolderSplit(row_->browser_, row_->items_, item().id,
                                  row_->on_tabs_changed_);
      }
    }

    void OnMouseCaptureLost() override {
      ApplyZenPressScale(row_, false);
      if (dragging_) {
        dragging_ = false;
        if (row_->section_ && !row_->items_.empty()) {
          row_->section_->OnFolderItemDragEnded(
              row_->folder_id_, row_->items_[0].id, row_->items_[0].url,
              gfx::Point(), /*cancelled=*/true);
        }
      }
    }

    void OnFocus() override {
      views::View::OnFocus();
      row_->OnHoverChanged();
    }

    void OnBlur() override {
      views::View::OnBlur();
      row_->OnHoverChanged();
    }

    bool OnKeyPressed(const ui::KeyEvent& event) override {
      if (event.key_code() == ui::VKEY_RETURN ||
          event.key_code() == ui::VKEY_SPACE) {
        OpenOrSwitchToFolderSplit(row_->browser_, row_->items_, item().id,
                                  row_->on_tabs_changed_);
        return true;
      }
      if (event.key_code() == ui::VKEY_DELETE ||
          event.key_code() == ui::VKEY_BACK) {
        row_->RemoveHalf(index_);
        return true;
      }
      return false;
    }

    // views::ContextMenuController:
    void ShowContextMenuForViewImpl(
        views::View* source,
        const gfx::Point& point,
        ui::mojom::MenuSourceType source_type) override {
      row_->ShowMenu(index_, point);
    }

   private:
    void LoadFavicon() {
      const FolderItem& item = row_->items_[index_];
      if (!row_->browser_ || !item.url.is_valid()) {
        return;
      }
      favicon::FaviconService* favicon_service =
          FaviconServiceFactory::GetForProfile(
              row_->browser_->GetProfile(), ServiceAccessType::EXPLICIT_ACCESS);
      if (!favicon_service) {
        return;
      }
      favicon_service->GetFaviconImageForPageURL(
          item.url,
          base::BindOnce(&HalfCell::OnFaviconReady, weak_factory_.GetWeakPtr()),
          &favicon_tracker_);
    }

    void OnFaviconReady(const favicon_base::FaviconImageResult& result) {
      if (!result.image.IsEmpty()) {
        has_favicon_ = true;
        icon_->SetImage(ui::ImageModel::FromImage(result.image));
      }
    }

    void UpdateActionButtonIcon() {
      const ui::ColorProvider* cp = GetColorProvider();
      if (!cp || !action_btn_) {
        return;
      }
      const int close_icon_size =
          GetLayoutConstant(LayoutConstant::kTabCloseButtonSize);
      const gfx::VectorIcon& icon =
          any_open_ ? kRemoveIcon : kCloseWeight500CustomIcon;
      const SkColor normal =
          cp->GetColor(kColorTabForegroundInactiveFrameActive);
      const SkColor active = cp->GetColor(kColorTabForegroundActiveFrameActive);
      action_btn_->SetImageModel(
          views::Button::STATE_NORMAL,
          ui::ImageModel::FromVectorIcon(icon, normal, close_icon_size));
      action_btn_->SetImageModel(
          views::Button::STATE_HOVERED,
          ui::ImageModel::FromVectorIcon(icon, active, close_icon_size));
      action_btn_->SetImageModel(
          views::Button::STATE_PRESSED,
          ui::ImageModel::FromVectorIcon(icon, active, close_icon_size));
      const std::u16string action_label =
          any_open_ ? u"Close live tabs (keep in folder)"
                    : u"Remove from folder";
      action_btn_->SetTooltipText(action_label);
      action_btn_->GetViewAccessibility().SetName(action_label);
    }

    void UpdateTextAndHover() {
      const bool hovered = IsMouseHovered();
      const bool focused =
          HasFocus() || (action_btn_ && action_btn_->HasFocus());
      action_btn_->SetVisible(hovered || focused);
      if (const ui::ColorProvider* cp = GetColorProvider()) {
        const SkColor active_fg =
            cp->GetColor(kColorTabForegroundActiveFrameActive);
        const SkColor inactive_fg =
            cp->GetColor(kColorTabForegroundInactiveFrameActive);
        SkColor final_fg;
        if (is_active_ || hovered) {
          final_fg = active_fg;
        } else if (any_active_) {
          final_fg = SkColorSetA(active_fg, 0xCC);
        } else if (!is_open_) {
          final_fg = SkColorSetA(inactive_fg, 0xB8);
        } else {
          final_fg = inactive_fg;
        }
        label_->SetEnabledColor(final_fg);
      }
    }

    void ActionPressed() {
      if (any_open_) {
        row_->UnloadSplit();
      } else {
        row_->RemoveHalf(index_);
      }
    }

    raw_ptr<FolderSplitRow> row_;
    size_t index_;
    bool is_active_ = false;
    bool is_open_ = false;
    bool any_active_ = false;
    bool any_open_ = false;
    bool has_favicon_ = false;
    bool dragging_ = false;
    gfx::Point press_location_;
    raw_ptr<views::ImageView> icon_ = nullptr;
    raw_ptr<views::Label> label_ = nullptr;
    raw_ptr<views::ImageButton> action_btn_ = nullptr;
    base::CancelableTaskTracker favicon_tracker_;
    base::WeakPtrFactory<HalfCell> weak_factory_{this};
  };

  bool IsAnyCellHovered() const {
    if (IsMouseHovered()) {
      return true;
    }
    for (const HalfCell* cell : cells_) {
      if (cell->IsMouseHovered()) {
        return true;
      }
    }
    return false;
  }

  void OnHoverChanged() {
    for (HalfCell* cell : cells_) {
      cell->RefreshVisuals();
    }
    SchedulePaint();
  }

  void UnloadSplit() {
    std::vector<std::string> ids;
    ids.reserve(items_.size());
    for (const FolderItem& item : items_) {
      ids.push_back(item.id);
    }
    if (section_) {
      section_->CloseLiveFolderTabs(ids);
    } else {
      CloseLiveTabsForItems(browser_, ids);
    }
  }

  void Unsplit() {
    if (!browser_ || items_.empty()) {
      return;
    }
    bool unsplit_live = false;
    if (TabStripModel* model = browser_->GetTabStripModel()) {
      for (const FolderItem& item : items_) {
        int idx = FindLiveTabIndexForItem(model, item.id);
        if (idx != TabStripModel::kNoTab) {
          if (auto sid = model->GetSplitForTab(idx)) {
            model->RemoveSplit(*sid);
            unsplit_live = true;
            break;
          }
        }
      }
    }
    if (!unsplit_live && !items_[0].split_id.empty()) {
      ClearFolderSplitId(browser_->GetProfile()->GetPrefs(), folder_id_,
                         items_[0].split_id);
    }
  }

  void RemoveHalf(size_t index) {
    if (!browser_ || index >= items_.size()) {
      return;
    }
    PrefService* prefs = browser_->GetProfile()->GetPrefs();
    const std::string folder_id = folder_id_;
    const std::string item_id = items_[index].id;
    CloseLiveTabForItem(browser_, item_id);
    RemoveItemFromFolder(prefs, folder_id, item_id);
  }

  void RemoveAll() {
    if (!browser_) {
      return;
    }
    PrefService* prefs = browser_->GetProfile()->GetPrefs();
    const std::string folder_id = folder_id_;
    std::vector<std::string> item_ids;
    item_ids.reserve(items_.size());
    for (const FolderItem& item : items_) {
      item_ids.push_back(item.id);
    }
    UnloadSplit();
    RemoveItemsFromFolder(prefs, folder_id, item_ids);
  }

  void ShowMenu(size_t cell_index, const gfx::Point& screen_pt) {
    menu_cell_index_ = cell_index;
    menu_model_ = std::make_unique<ui::SimpleMenuModel>(this);
    menu_model_->AddItem(kSplitCmdOpen, u"Open split view");
    if (any_open_) {
      menu_model_->AddItem(kSplitCmdUnload, u"Close live tabs (keep in folder)");
    }
    menu_model_->AddItem(kSplitCmdUnsplit, u"Unsplit tabs");
    menu_model_->AddItem(kSplitCmdMoveOut, u"Move out to Today");
    menu_model_->AddSeparator(ui::NORMAL_SEPARATOR);
    menu_model_->AddItem(kSplitCmdRemoveItem, u"Remove tab from folder");
    menu_model_->AddItem(kSplitCmdRemoveAll, u"Remove split from folder");

    menu_runner_ = std::make_unique<views::MenuRunner>(
        menu_model_.get(), views::MenuRunner::CONTEXT_MENU);
    menu_runner_->RunMenuAt(GetWidget(), nullptr,
                            gfx::Rect(screen_pt, gfx::Size()),
                            views::MenuAnchorPosition::kTopLeft,
                            ui::mojom::MenuSourceType::kMouse);
  }

  raw_ptr<BrowserWindowInterface> browser_;
  raw_ptr<RippleFoldersSectionView> section_;
  std::string folder_id_;
  std::vector<FolderItem> items_;
  base::RepeatingClosure on_tabs_changed_;
  bool any_active_ = false;
  bool any_open_ = false;
  size_t menu_cell_index_ = 0;
  std::vector<raw_ptr<HalfCell>> cells_;
  std::unique_ptr<ui::SimpleMenuModel> menu_model_;
  std::unique_ptr<views::MenuRunner> menu_runner_;
};

BEGIN_METADATA(FolderSplitRow)
END_METADATA

BEGIN_METADATA(FolderSplitRow, HalfCell)
END_METADATA

// Header row of a folder card: [folder icon]  Name ........... [•••] [›/⌄]
class FolderHeaderRow : public views::View,
                        public views::ContextMenuController {
  METADATA_HEADER(FolderHeaderRow, views::View)

 public:
  FolderHeaderRow(const Folder& folder,
                  base::RepeatingClosure on_toggle,
                  base::RepeatingClosure on_rename,
                  base::RepeatingCallback<void(views::View*)> on_menu)
      : collapsed_(folder.collapsed),
        on_toggle_(std::move(on_toggle)),
        on_rename_(std::move(on_rename)),
        on_menu_(std::move(on_menu)) {
    SetNotifyEnterExitOnChild(true);
    SetFocusBehavior(FocusBehavior::ALWAYS);
    views::FocusRing::Install(this);
    views::InstallRoundRectHighlightPathGenerator(
        this, gfx::Insets(),
        GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius));
    set_context_menu_controller(this);
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::TLBR(0, 8, 0, 6), 0));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    folder_icon_ = AddChildView(std::make_unique<ZenFolderIconView>(
        folder.color, folder.collapsed ? 0.0f : 1.0f));
    folder_icon_->SetProperty(views::kMarginsKey,
                              gfx::Insets::TLBR(0, 0, 0, kIconLabelGap - 2));

    const std::u16string display_name =
        folder.name.empty() ? u"Untitled Folder" : folder.name;
    GetViewAccessibility().SetRole(ax::mojom::Role::kTreeItem);
    GetViewAccessibility().SetName(display_name);
    if (collapsed_) {
      GetViewAccessibility().SetIsCollapsed();
    } else {
      GetViewAccessibility().SetIsExpanded();
    }
    title_ = AddChildView(std::make_unique<views::Label>(display_name));
    title_->SetFontList(
        gfx::FontList().DeriveWithWeight(gfx::Font::Weight::MEDIUM));
    title_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    title_->SetElideBehavior(gfx::FADE_TAIL);
    title_->SetAutoColorReadabilityEnabled(false);
    title_->SetSubpixelRenderingEnabled(false);
    title_->SetCanProcessEventsWithinSubtree(false);
    layout->SetFlexForView(title_, 1);

    more_btn_ = AddChildView(views::CreateVectorImageButtonWithNativeTheme(
        base::BindRepeating(&FolderHeaderRow::MorePressed,
                            base::Unretained(this)),
        kMoreVertIcon, 15, kColorTabForegroundInactiveFrameActive,
        kColorTabForegroundInactiveFrameActive,
        kColorTabForegroundActiveFrameActive));
    more_btn_->SetPreferredSize(gfx::Size(22, 22));
    more_btn_->SetFocusBehavior(FocusBehavior::ALWAYS);
    more_btn_->SetTooltipText(u"Folder options");
    more_btn_->GetViewAccessibility().SetName(u"Folder options");
    views::InstallRoundRectHighlightPathGenerator(more_btn_, gfx::Insets(), 6);
    more_btn_->SetVisible(false);

    chevron_ = AddChildView(std::make_unique<views::ImageView>());
    chevron_->SetCanProcessEventsWithinSubtree(false);
  }

  void SetCollapsedVisual(bool collapsed) {
    if (collapsed_ == collapsed) {
      return;
    }
    collapsed_ = collapsed;
    if (collapsed_) {
      GetViewAccessibility().SetIsCollapsed();
    } else {
      GetViewAccessibility().SetIsExpanded();
    }
    UpdateIconsAndColors();
  }

  void SetOpenProgress(float progress) {
    if (folder_icon_) {
      folder_icon_->SetOpenProgress(progress);
    }
  }

  void SetHasActive(bool has_active) {
    if (folder_icon_) {
      folder_icon_->SetHasActive(has_active);
    }
  }

  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    const int width =
        available_size.width().is_bounded() ? available_size.width().value() : 0;
    return gfx::Size(width, FolderRowHeight());
  }

  std::u16string GetRenderedTooltipText(const gfx::Point& p) const override {
    return title_ ? std::u16string(title_->GetText()) : std::u16string();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    PaintFolderRowPill(canvas, GetColorProvider(), GetLocalBounds(),
                       /*active=*/false, /*hovered=*/IsMouseHovered());
    views::View::OnPaint(canvas);
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    UpdateIconsAndColors();
    UpdateHover();
  }

  void OnMouseEntered(const ui::MouseEvent& event) override { UpdateHover(); }
  void OnMouseExited(const ui::MouseEvent& event) override { UpdateHover(); }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (event.IsLeftMouseButton()) {
      ApplyZenPressScale(this, true, 0.985f);
    }
    if (event.IsLeftMouseButton() && event.GetClickCount() == 2) {
      pending_toggle_timer_.Stop();
      if (on_rename_) {
        on_rename_.Run();
      }
      return true;
    }
    return event.IsLeftMouseButton() || event.IsRightMouseButton();
  }

  void OnMouseReleased(const ui::MouseEvent& event) override {
    ApplyZenPressScale(this, false);
    if (!HitTestPoint(event.location())) {
      return;
    }
    if (event.IsRightMouseButton()) {
      pending_toggle_timer_.Stop();
      gfx::Point screen_pt = event.location();
      views::View::ConvertPointToScreen(this, &screen_pt);
      ShowContextMenuForView(this, screen_pt,
                             ui::mojom::MenuSourceType::kMouse);
    } else if (event.IsLeftMouseButton() && event.GetClickCount() < 2) {
      pending_toggle_timer_.Start(FROM_HERE, views::GetDoubleClickInterval(),
                                  on_toggle_);
    }
  }

  void OnMouseCaptureLost() override { ApplyZenPressScale(this, false); }

  void OnFocus() override {
    views::View::OnFocus();
    UpdateHover();
  }

  void OnBlur() override {
    views::View::OnBlur();
    UpdateHover();
  }

  bool OnKeyPressed(const ui::KeyEvent& event) override {
    if (event.key_code() == ui::VKEY_RETURN ||
        event.key_code() == ui::VKEY_SPACE) {
      if (on_toggle_) {
        on_toggle_.Run();
      }
      return true;
    }
    if (event.key_code() == ui::VKEY_RIGHT && collapsed_) {
      if (on_toggle_) {
        on_toggle_.Run();
      }
      return true;
    }
    if (event.key_code() == ui::VKEY_LEFT && !collapsed_) {
      if (on_toggle_) {
        on_toggle_.Run();
      }
      return true;
    }
    return false;
  }

  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(
      views::View* source,
      const gfx::Point& point,
      ui::mojom::MenuSourceType source_type) override {
    if (on_menu_) {
      on_menu_.Run(this);
    }
  }

 private:
  void MorePressed() { on_menu_.Run(more_btn_); }

  void UpdateIconsAndColors() {
    const ui::ColorProvider* cp = GetColorProvider();
    if (!cp) {
      return;
    }
    const SkColor fg = cp->GetColor(
        collapsed_ ? kColorTabForegroundInactiveFrameActive
                   : kColorTabForegroundActiveFrameActive);
    title_->SetEnabledColor(fg);
    if (folder_icon_) {
      folder_icon_->SchedulePaint();
    }
    chevron_->SetImage(ui::ImageModel::FromVectorIcon(
        collapsed_ ? kKeyboardArrowRightIcon : kKeyboardArrowDownIcon,
        SkColorSetA(fg, 0x88), kIconSize));
  }

  void UpdateHover() {
    const bool focused = HasFocus() || (more_btn_ && more_btn_->HasFocus());
    more_btn_->SetVisible(IsMouseHovered() || focused);
    SchedulePaint();
  }

  bool collapsed_;
  base::RepeatingClosure on_toggle_;
  base::RepeatingClosure on_rename_;
  base::RepeatingCallback<void(views::View*)> on_menu_;
  base::OneShotTimer pending_toggle_timer_;
  raw_ptr<ZenFolderIconView> folder_icon_ = nullptr;
  raw_ptr<views::Label> title_ = nullptr;
  raw_ptr<views::ImageButton> more_btn_ = nullptr;
  raw_ptr<views::ImageView> chevron_ = nullptr;
};

BEGIN_METADATA(FolderHeaderRow)
END_METADATA

// Compact sub-group header inside an expanded folder when a TabGroup was
// dropped into the folder.
class FolderGroupHeaderRow : public views::View {
  METADATA_HEADER(FolderGroupHeaderRow, views::View)

 public:
  FolderGroupHeaderRow(std::u16string title, SkColor color)
      : color_(color) {
    SetPreferredSize(gfx::Size(0, 24));
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::TLBR(2, 18, 2, 6), 6));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    label_ = AddChildView(std::make_unique<views::Label>(
        title.empty() ? u"Group" : std::move(title)));
    label_->SetFontList(
        gfx::FontList().DeriveWithSizeDelta(-1).DeriveWithWeight(
            gfx::Font::Weight::MEDIUM));
    label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    label_->SetElideBehavior(gfx::FADE_TAIL);
    label_->SetAutoColorReadabilityEnabled(false);
    label_->SetSubpixelRenderingEnabled(false);
    layout->SetFlexForView(label_, 1);
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    if (const ui::ColorProvider* cp = GetColorProvider(); cp && label_) {
      label_->SetEnabledColor(cp->GetColor(kColorTabForegroundActiveFrameActive));
    }
  }

  void OnPaint(gfx::Canvas* canvas) override {
    views::View::OnPaint(canvas);
    const ui::ColorProvider* cp = GetColorProvider();
    const SkColor dot_color =
        color_ != SK_ColorTRANSPARENT
            ? color_
            : (cp ? cp->GetColor(kColorTabForegroundInactiveFrameActive)
                  : SK_ColorTRANSPARENT);
    cc::PaintFlags dot;
    dot.setAntiAlias(true);
    dot.setColor(dot_color);
    canvas->DrawCircle(gfx::PointF(10.5f, height() / 2.f), 3.5f, dot);
  }

 private:
  SkColor color_;
  raw_ptr<views::Label> label_ = nullptr;
};

BEGIN_METADATA(FolderGroupHeaderRow)
END_METADATA

// Full folder card: full-width header + smoothly animated vertical-only
// 10px-radius translucent box wrapping the header and saved tab items.
class RippleFolderCardView : public views::View,
                             public gfx::AnimationDelegate,
                             public ui::SimpleMenuModel::Delegate {
  METADATA_HEADER(RippleFolderCardView, views::View)

 public:
  RippleFolderCardView(BrowserWindowInterface* browser,
                       RippleFoldersSectionView* section,
                       Folder folder,
                       size_t index_in_space,
                       size_t total_in_space,
                       base::RepeatingClosure on_height_changed,
                       base::RepeatingClosure on_animation_frame)
      : browser_(browser),
        section_(section),
        folder_(std::move(folder)),
        index_in_space_(index_in_space),
        total_in_space_(total_in_space),
        on_height_changed_(std::move(on_height_changed)),
        on_animation_frame_(std::move(on_animation_frame)),
        expand_animation_(this) {
    expand_animation_.SetSlideDuration(kFolderAnimDuration);
    expand_animation_.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
    expand_animation_.Reset(folder_.collapsed ? 0.0 : 1.0);

    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    layer()->SetMasksToBounds(true);
    layer()->SetRoundedCornerRadius(gfx::RoundedCornersF(kBoxCornerRadius));

    header_ = AddChildView(std::make_unique<FolderHeaderRow>(
        folder_,
        base::BindRepeating(&RippleFolderCardView::ToggleCollapsed,
                            base::Unretained(this)),
        base::BindRepeating(&RippleFolderCardView::OpenRenameDialog,
                            base::Unretained(this)),
        base::BindRepeating(&RippleFolderCardView::ShowMenu,
                            base::Unretained(this))));

    items_box_ = AddChildView(std::make_unique<views::BoxLayoutView>());
    items_box_->SetPaintToLayer();
    items_box_->layer()->SetFillsBoundsOpaquely(false);
    items_box_->layer()->SetOpacity(folder_.collapsed ? 0.0f : 1.0f);
    items_box_->SetOrientation(views::BoxLayout::Orientation::kVertical);
    items_box_->SetCrossAxisAlignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);
    items_box_->SetInsideBorderInsets(
        gfx::Insets::TLBR(2, kBoxInnerPad, kBoxInnerPad, kBoxInnerPad));
    items_box_->SetBetweenChildSpacing(2);
    items_box_->SetVisible(!folder_.collapsed);

    if (folder_.items.empty()) {
      auto* hint = items_box_->AddChildView(
          std::make_unique<views::Label>(u"Empty folder"));
      hint->SetHorizontalAlignment(gfx::ALIGN_LEFT);
      hint->SetAutoColorReadabilityEnabled(false);
      hint->SetSubpixelRenderingEnabled(false);
      hint->SetBorder(
          views::CreateEmptyBorder(gfx::Insets::TLBR(4, 8, 4, 8)));
      empty_hint_ = hint;
    } else {
      std::string last_group_id;
      for (size_t i = 0; i < folder_.items.size();) {
        const FolderItem& item = folder_.items[i];
        if (!item.group_id.empty() && item.group_id != last_group_id) {
          items_box_->AddChildView(std::make_unique<FolderGroupHeaderRow>(
              item.group_title, item.group_color));
        }
        last_group_id = item.group_id;
        if (!item.split_id.empty()) {
          std::vector<FolderItem> split_items;
          split_items.push_back(item);
          size_t j = i + 1;
          while (j < folder_.items.size() &&
                 folder_.items[j].split_id == item.split_id) {
            split_items.push_back(folder_.items[j]);
            ++j;
          }
          if (split_items.size() >= 2) {
            items_box_->AddChildView(std::make_unique<FolderSplitRow>(
                browser_, section_, folder_.id, std::move(split_items),
                on_height_changed_));
            i = j;
            continue;
          }
        }
        items_box_->AddChildView(std::make_unique<FolderItemRow>(
            browser_, section_, folder_.id, item, on_height_changed_));
        ++i;
      }
    }

    // Added after `items_box_` with its own layer so the placement bar with
    // leading hollow circle always composites above folder item rows.
    drop_indicator_ = AddChildView(std::make_unique<DropIndicatorView>(this));
    drop_indicator_->SetProperty(views::kViewIgnoredByLayoutKey, true);
  }

  const std::string& folder_id() const { return folder_.id; }

  void UpdateLiveItems(const std::string& active_item_id,
                       const std::set<std::string>& open_item_ids) {
    bool folder_has_active = false;
    for (views::View* child : items_box_->children()) {
      if (auto* row = views::AsViewClass<FolderItemRow>(child)) {
        const bool active =
            !active_item_id.empty() && row->item_id() == active_item_id;
        const bool open = active || open_item_ids.contains(row->item_id());
        if (active) {
          folder_has_active = true;
        }
        row->SetLiveState(active, open);
      } else if (auto* split_row = views::AsViewClass<FolderSplitRow>(child)) {
        if (split_row->UpdateLiveState(active_item_id, open_item_ids)) {
          folder_has_active = true;
        }
      }
    }
    if (header_) {
      header_->SetHasActive(folder_has_active);
    }
  }

  void SetReorderDropIndex(std::optional<size_t> index) {
    if (reorder_drop_index_ == index) {
      return;
    }
    reorder_drop_index_ = index;
    UpdateDropIndicatorBounds();
  }

  size_t GetDropIndexForScreenPoint(const gfx::Point& screen_point) const {
    if (folder_.items.empty()) {
      return 0;
    }
    if (!items_box_->GetVisible()) {
      return folder_.items.size();
    }
    size_t idx = 0;
    for (views::View* child : items_box_->children()) {
      size_t count = 0;
      if (views::IsViewClass<FolderItemRow>(child)) {
        count = 1;
      } else if (auto* split_row = views::AsViewClass<FolderSplitRow>(child)) {
        count = split_row->item_count();
      } else {
        continue;
      }
      const gfx::Rect r = child->GetBoundsInScreen();
      if (screen_point.y() < r.CenterPoint().y()) {
        return idx;
      }
      idx += count;
    }
    return idx;
  }

  void SetCollapsedAnimated(bool collapsed) {
    if (folder_.collapsed == collapsed) {
      return;
    }
    folder_.collapsed = collapsed;
    header_->SetCollapsedVisual(collapsed);
    items_box_->SetVisible(true);
    if (collapsed) {
      expand_animation_.Hide();
    } else {
      expand_animation_.Show();
    }
  }

  void SetDropTargetHighlighted(bool highlighted) {
    if (drop_highlighted_ == highlighted) {
      return;
    }
    drop_highlighted_ = highlighted;
    ApplyZenPressScale(this, highlighted, 1.015f);
    SchedulePaint();
  }

  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    const int width =
        available_size.width().is_bounded() ? available_size.width().value() : 0;
    const double progress = expand_animation_.GetCurrentValue();
    const int full_items_height =
        items_box_->GetPreferredSize(views::SizeBounds(width, {})).height();
    const int animated_items_height =
        base::ClampRound(full_items_height * progress);
    return gfx::Size(width, FolderRowHeight() + animated_items_height);
  }

  void Layout(PassKey) override {
    const int w = width();
    const int row_h = FolderRowHeight();
    header_->SetBounds(0, 0, w, row_h);
    const int remaining_h = std::max(0, height() - row_h);
    if (remaining_h > 0) {
      const int full_h =
          items_box_->GetPreferredSize(views::SizeBounds(w, {})).height();
      items_box_->SetVisible(true);
      items_box_->SetBounds(0, row_h, w, std::max(remaining_h, full_h));
    } else {
      items_box_->SetVisible(false);
      items_box_->SetBounds(0, row_h, w, 0);
    }
    UpdateDropIndicatorBounds();
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    if (empty_hint_) {
      if (const ui::ColorProvider* cp = GetColorProvider()) {
        const SkColor fg = cp->GetColor(kColorTabForegroundInactiveFrameActive);
        empty_hint_->SetEnabledColor(SkColorSetA(fg, 0x78));
      }
    }
    SchedulePaint();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const double progress = expand_animation_.GetCurrentValue();
    if (progress > 0.01 || drop_highlighted_) {
      if (const ui::ColorProvider* cp = GetColorProvider()) {
        const SkColor fg = cp->GetColor(kColorTabForegroundActiveFrameActive);
        const bool is_grey = folder_.color == SK_ColorTRANSPARENT;
        const SkColor base_color = is_grey ? fg : folder_.color;

        const double alpha_scale = drop_highlighted_ ? 1.0 : progress;
        const U8CPU fill_alpha = base::ClampRound<U8CPU>(
            (drop_highlighted_ ? 0x26 : (is_grey ? 0x0B : 0x10)) * alpha_scale);
        const U8CPU stroke_alpha = base::ClampRound<U8CPU>(
            (drop_highlighted_ ? 0xAA : (is_grey ? 0x16 : 0x26)) * alpha_scale);

        cc::PaintFlags fill;
        fill.setAntiAlias(true);
        fill.setStyle(cc::PaintFlags::kFill_Style);
        fill.setColor(SkColorSetA(base_color, fill_alpha));
        canvas->DrawRoundRect(gfx::RectF(GetLocalBounds()), kBoxCornerRadius,
                              fill);

        cc::PaintFlags stroke;
        stroke.setAntiAlias(true);
        stroke.setStyle(cc::PaintFlags::kStroke_Style);
        stroke.setStrokeWidth(drop_highlighted_ ? 2.0f : 1.0f);
        stroke.setColor(SkColorSetA(base_color, stroke_alpha));
        gfx::RectF stroke_rect(GetLocalBounds());
        stroke_rect.Inset(drop_highlighted_ ? 1.0f : 0.5f);
        canvas->DrawRoundRect(stroke_rect, kBoxCornerRadius - 0.5f, stroke);
      }
    }
    views::View::OnPaint(canvas);
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    const float progress = static_cast<float>(expand_animation_.GetCurrentValue());
    if (header_) {
      header_->SetOpenProgress(progress);
    }
    if (items_box_->layer()) {
      items_box_->layer()->SetOpacity(progress);
    }
    InvalidateLayout();
    SchedulePaint();
    if (on_animation_frame_) {
      on_animation_frame_.Run();
    } else if (on_height_changed_) {
      on_height_changed_.Run();
    }
  }

  void AnimationEnded(const gfx::Animation* animation) override {
    const float progress = folder_.collapsed ? 0.0f : 1.0f;
    if (header_) {
      header_->SetOpenProgress(progress);
    }
    if (items_box_->layer()) {
      items_box_->layer()->SetOpacity(progress);
    }
    if (folder_.collapsed) {
      items_box_->SetVisible(false);
    }
    InvalidateLayout();
    SchedulePaint();
    if (on_animation_frame_) {
      on_animation_frame_.Run();
    } else if (on_height_changed_) {
      on_height_changed_.Run();
    }
  }

  // ui::SimpleMenuModel::Delegate:
  void ExecuteCommand(int command_id, int event_flags) override {
    if (!browser_) {
      return;
    }
    PrefService* prefs = browser_->GetProfile()->GetPrefs();
    switch (command_id) {
      case kCmdRenameColor:
        ShowFolderDialog(header_, browser_, folder_);
        break;
      case kCmdAddCurrentTab: {
        base::RepeatingClosure on_height_changed = on_height_changed_;
        TabStripModel* model = browser_->GetTabStripModel();
        if (model && model->GetActiveWebContents()) {
          const int active_idx = model->active_index();
          std::vector<tabs::TabInterface*> tabs_to_add;
          std::string split_id_str;
          if (std::optional<split_tabs::SplitTabId> split_id =
                  model->GetSplitForTab(active_idx)) {
            split_id_str = split_id->ToString();
            if (split_tabs::SplitTabData* split_data =
                    model->GetSplitData(*split_id)) {
              tabs_to_add = split_data->ListTabs();
            }
          }
          if (tabs_to_add.empty()) {
            if (tabs::TabInterface* t = model->GetTabAtIndex(active_idx)) {
              tabs_to_add.push_back(t);
            }
          }
          std::vector<NewFolderItem> batch;
          std::vector<content::WebContents*> batch_wcs;
          for (tabs::TabInterface* t : tabs_to_add) {
            content::WebContents* wc = t ? t->GetContents() : nullptr;
            if (!wc) {
              continue;
            }
            NewFolderItem entry;
            entry.url = wc->GetVisibleURL();
            entry.title = wc->GetTitle();
            entry.split_id = split_id_str;
            batch.push_back(std::move(entry));
            batch_wcs.push_back(wc);
          }
          std::vector<std::string> added_ids =
              AddItemsToFolder(prefs, folder_.id, std::move(batch));
          for (size_t i = 0; i < added_ids.size() && i < batch_wcs.size(); ++i) {
            if (!added_ids[i].empty()) {
              SetWebContentsFolderItemId(batch_wcs[i], added_ids[i]);
            }
          }
          if (on_height_changed) {
            on_height_changed.Run();
          }
        }
        break;
      }
      case kCmdNewTabInFolder: {
        base::RepeatingClosure on_height_changed = on_height_changed_;
        content::WebContents& wc =
            chrome::NewTab(browser_, NewTabTypes::kNewTabButton);
        const std::string item_id = AddItemToFolder(
            prefs, folder_.id, GURL("chrome://newtab/"), u"New Tab");
        if (!item_id.empty()) {
          SetWebContentsFolderItemId(&wc, item_id);
        }
        if (on_height_changed) {
          on_height_changed.Run();
        }
        break;
      }
      case kCmdToggleCollapse:
        SetFolderCollapsed(prefs, folder_.id, !folder_.collapsed);
        break;
      case kCmdUnloadAllTabs: {
        // Zen: close all live tabs belonging to this folder while keeping
        // their saved items, then collapse the folder.
        std::vector<std::string> ids;
        ids.reserve(folder_.items.size());
        for (const FolderItem& item : folder_.items) {
          ids.push_back(item.id);
        }
        if (section_) {
          section_->CloseLiveFolderTabs(ids);
        } else {
          CloseLiveTabsForItems(browser_, ids);
        }
        SetFolderCollapsed(prefs, folder_.id, true);
        break;
      }
      case kCmdUnpackToToday: {
        // Zen: move all folder items back out into the main Today tab list
        // and remove the folder.
        BrowserWindowInterface* browser = browser_;
        base::RepeatingClosure on_height_changed = on_height_changed_;
        const std::vector<FolderItem> items = folder_.items;
        const std::string fid = folder_.id;
        for (size_t i = 0; i < items.size();) {
          if (!items[i].split_id.empty()) {
            std::vector<FolderItem> split_items;
            split_items.push_back(items[i]);
            size_t j = i + 1;
            while (j < items.size() &&
                   items[j].split_id == items[i].split_id) {
              split_items.push_back(items[j]);
              ++j;
            }
            if (split_items.size() >= 2) {
              MoveFolderSplitOutToToday(browser, fid, split_items,
                                        on_height_changed);
              i = j;
              continue;
            }
          }
          MoveFolderItemOutToToday(browser, fid, items[i].id, items[i].url,
                                   on_height_changed);
          ++i;
        }
        DeleteFolder(prefs, fid);
        break;
      }
      case kCmdMoveUp:
        ReorderFolderInSpace(prefs, folder_.id, -1);
        break;
      case kCmdMoveDown:
        ReorderFolderInSpace(prefs, folder_.id, 1);
        break;
      case kCmdDeleteFolder: {
        std::vector<std::string> ids;
        ids.reserve(folder_.items.size());
        for (const FolderItem& item : folder_.items) {
          ids.push_back(item.id);
        }
        if (section_) {
          section_->CloseLiveFolderTabs(ids);
        } else {
          CloseLiveTabsForItems(browser_, ids);
        }
        DeleteFolder(prefs, folder_.id);
        break;
      }
      default:
        if (command_id >= kCmdMoveToSpaceFirst) {
          const size_t idx =
              static_cast<size_t>(command_id - kCmdMoveToSpaceFirst);
          if (idx < move_space_ids_.size()) {
            std::vector<std::string> ids;
            ids.reserve(folder_.items.size());
            for (const FolderItem& item : folder_.items) {
              ids.push_back(item.id);
            }
            if (section_) {
              section_->CloseLiveFolderTabs(ids);
            } else {
              CloseLiveTabsForItems(browser_, ids);
            }
            MoveFolderToSpace(prefs, folder_.id, move_space_ids_[idx]);
          }
        }
        break;
    }
  }

 private:
  void ToggleCollapsed() {
    if (browser_) {
      SetFolderCollapsed(browser_->GetProfile()->GetPrefs(), folder_.id,
                         !folder_.collapsed);
    }
  }

  void OpenRenameDialog() { ShowFolderDialog(header_, browser_, folder_); }

  void ShowMenu(views::View* anchor) {
    menu_model_ = std::make_unique<ui::SimpleMenuModel>(this);
    menu_model_->AddItem(kCmdRenameColor, u"Rename / Color…");
    menu_model_->AddItem(kCmdAddCurrentTab, u"Add current tab");
    menu_model_->AddItem(kCmdNewTabInFolder, u"New tab");
    menu_model_->AddSeparator(ui::NORMAL_SEPARATOR);
    if (!folder_.items.empty()) {
      menu_model_->AddItem(kCmdUnloadAllTabs, u"Unload all open tabs");
      menu_model_->AddItem(kCmdUnpackToToday, u"Unpack tabs to Today");
    }
    move_space_ids_.clear();
    move_space_submenu_ = nullptr;
    if (RippleSpaceController* space_ctrl =
            RippleSpaceController::From(browser_)) {
      const std::vector<Space> spaces = space_ctrl->GetSpaces();
      if (spaces.size() > 1) {
        move_space_submenu_ = std::make_unique<ui::SimpleMenuModel>(this);
        for (const Space& space : spaces) {
          if (space.id == folder_.space_id) {
            continue;
          }
          const int cmd_id =
              kCmdMoveToSpaceFirst + static_cast<int>(move_space_ids_.size());
          move_space_ids_.push_back(space.id);
          move_space_submenu_->AddItem(cmd_id, space.name);
        }
        if (!move_space_ids_.empty()) {
          menu_model_->AddSubMenu(0, u"Move to Space",
                                  move_space_submenu_.get());
        }
      }
    }
    if (total_in_space_ > 1) {
      if (index_in_space_ > 0) {
        menu_model_->AddItem(kCmdMoveUp, u"Move folder up");
      }
      if (index_in_space_ + 1 < total_in_space_) {
        menu_model_->AddItem(kCmdMoveDown, u"Move folder down");
      }
    }
    menu_model_->AddItem(kCmdToggleCollapse,
                         folder_.collapsed ? u"Expand folder"
                                           : u"Collapse folder");
    menu_model_->AddSeparator(ui::NORMAL_SEPARATOR);
    menu_model_->AddItem(kCmdDeleteFolder, u"Delete folder");

    menu_runner_ = std::make_unique<views::MenuRunner>(
        menu_model_.get(), views::MenuRunner::CONTEXT_MENU);
    menu_runner_->RunMenuAt(GetWidget(), nullptr, anchor->GetBoundsInScreen(),
                            views::MenuAnchorPosition::kTopLeft,
                            ui::mojom::MenuSourceType::kMouse);
  }

  class DropIndicatorView : public views::View {
    METADATA_HEADER(DropIndicatorView, views::View)

   public:
    explicit DropIndicatorView(const RippleFolderCardView* card) : card_(card) {
      SetCanProcessEventsWithinSubtree(false);
      SetPaintToLayer();
      layer()->SetFillsBoundsOpaquely(false);
      SetVisible(false);
    }

    void OnPaint(gfx::Canvas* canvas) override {
      if (!card_ || !GetColorProvider() || width() <= 0 || height() <= 0) {
        return;
      }
      const SkColor fg =
          GetColorProvider()->GetColor(kColorTabForegroundActiveFrameActive);
      const SkColor indicator_color =
          card_->folder_.color == SK_ColorTRANSPARENT ? fg
                                                      : card_->folder_.color;
      const float cy = static_cast<float>(height()) * 0.5f;
      // Compensate for the folder card's inner padding (`kBoxInnerPad`) so the
      // circle + bar align cleanly with the folder item rows inside.
      const float circle_cx = static_cast<float>(kBoxInnerPad) + 7.0f;
      const float bar_x = circle_cx + 4.0f;
      const float bar_right_margin = static_cast<float>(kBoxInnerPad) + 6.0f;
      const float bar_w =
          std::max(0.0f, static_cast<float>(width()) - bar_x - bar_right_margin);

      cc::PaintFlags dot;
      dot.setAntiAlias(true);
      dot.setStyle(cc::PaintFlags::kStroke_Style);
      dot.setStrokeWidth(1.5f);
      dot.setColor(indicator_color);
      canvas->DrawCircle(gfx::PointF(circle_cx, cy), 3.0f, dot);

      cc::PaintFlags line;
      line.setAntiAlias(true);
      line.setColor(indicator_color);
      canvas->DrawRoundRect(gfx::RectF(bar_x, cy - 1.0f, bar_w, 2.0f), 1.0f,
                            line);
    }

   private:
    const raw_ptr<const RippleFolderCardView> card_;
  };

  void UpdateDropIndicatorBounds() {
    if (!drop_indicator_) {
      return;
    }
    if (!reorder_drop_index_.has_value() || !items_box_->GetVisible() ||
        width() <= 0) {
      drop_indicator_->SetVisible(false);
      return;
    }
    int indicator_y = items_box_->y() + 2;
    size_t cur = 0;
    for (views::View* child : items_box_->children()) {
      size_t count = 0;
      if (views::IsViewClass<FolderItemRow>(child)) {
        count = 1;
      } else if (auto* split_row = views::AsViewClass<FolderSplitRow>(child)) {
        count = split_row->item_count();
      } else {
        continue;
      }
      if (cur >= *reorder_drop_index_) {
        indicator_y = items_box_->y() + child->y();
        break;
      }
      indicator_y = items_box_->y() + child->bounds().bottom() + 1;
      cur += count;
    }
    drop_indicator_->SetBounds(0, indicator_y - 5, width(), 10);
    drop_indicator_->SetVisible(true);
    drop_indicator_->SchedulePaint();
  }

  raw_ptr<BrowserWindowInterface> browser_;
  raw_ptr<RippleFoldersSectionView> section_;
  Folder folder_;
  size_t index_in_space_ = 0;
  size_t total_in_space_ = 0;
  base::RepeatingClosure on_height_changed_;
  base::RepeatingClosure on_animation_frame_;
  gfx::SlideAnimation expand_animation_;
  bool drop_highlighted_ = false;
  std::optional<size_t> reorder_drop_index_;
  raw_ptr<FolderHeaderRow> header_ = nullptr;
  raw_ptr<views::BoxLayoutView> items_box_ = nullptr;
  raw_ptr<views::Label> empty_hint_ = nullptr;
  raw_ptr<DropIndicatorView> drop_indicator_ = nullptr;
  std::vector<std::string> move_space_ids_;
  std::unique_ptr<ui::SimpleMenuModel> move_space_submenu_;
  std::unique_ptr<ui::SimpleMenuModel> menu_model_;
  std::unique_ptr<views::MenuRunner> menu_runner_;
};

BEGIN_METADATA(RippleFolderCardView)
END_METADATA

BEGIN_METADATA(RippleFolderCardView, DropIndicatorView)
END_METADATA

}  // namespace

void ShowFolderDialog(views::View* anchor,
                      BrowserWindowInterface* browser,
                      std::optional<Folder> existing) {
  if (!anchor || !browser) {
    return;
  }
  const bool is_edit = existing.has_value();
  auto delegate = std::make_unique<views::BubbleDialogDelegate>(
      anchor, views::BubbleBorder::LEFT_TOP);
  delegate->SetTitle(is_edit ? u"Edit Folder" : u"New Folder");
  delegate->SetShowCloseButton(true);
  delegate->SetButtons(static_cast<int>(ui::mojom::DialogButton::kOk) |
                       static_cast<int>(ui::mojom::DialogButton::kCancel));
  delegate->SetButtonLabel(ui::mojom::DialogButton::kOk,
                           is_edit ? u"Save" : u"Create");
  delegate->set_corner_radius(12);
  delegate->set_margins(gfx::Insets::TLBR(12, 16, 16, 16));

  auto content = std::make_unique<FolderEditorContent>(
      delegate.get(), browser, std::move(existing));
  FolderEditorContent* content_ptr = content.get();
  delegate->SetInitiallyFocusedView(content_ptr->name_field());
  delegate->SetAcceptCallback(base::BindOnce(&FolderEditorContent::Commit,
                                             base::Unretained(content_ptr)));
  delegate->SetContentsView(std::move(content));

  views::BubbleDialogDelegate::CreateBubbleDeprecated(
      std::move(delegate), views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET)
      ->Show();
}

RippleFoldersSectionView::RippleFoldersSectionView(
    BrowserWindowInterface* browser,
    base::RepeatingClosure on_layout_changed)
    : browser_(browser), on_layout_changed_(std::move(on_layout_changed)) {
  auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical, gfx::Insets(), 4));
  layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);
}

RippleFoldersSectionView::~RippleFoldersSectionView() {
  if (controller_) {
    controller_->RemoveObserver(this);
  }
  if (browser_ && browser_->GetTabStripModel()) {
    browser_->GetTabStripModel()->RemoveObserver(this);
  }
}

// static
bool RippleFoldersSectionView::ShouldShow(BrowserWindowInterface* browser) {
  return IsRippleSidebarEnabled() && browser &&
         !browser->GetProfile()->IsOffTheRecord() &&
         browser->GetType() == BrowserWindowInterface::TYPE_NORMAL;
}

void RippleFoldersSectionView::SetCollapsed(bool collapsed) {
  if (collapsed_ == collapsed) {
    return;
  }
  collapsed_ = collapsed;
  SetVisible(!collapsed_ && has_folders_);
}

bool RippleFoldersSectionView::HasFolders() const {
  return has_folders_;
}

bool RippleFoldersSectionView::UpdateDragHover(const gfx::Point& screen_point) {
  std::string new_hovered;
  std::optional<size_t> new_insert_index;
  if (GetVisible()) {
    for (views::View* child : children()) {
      auto* card = views::AsViewClass<RippleFolderCardView>(child);
      if (!card) {
        continue;
      }
      const bool hit = card->GetBoundsInScreen().Contains(screen_point);
      card->SetDropTargetHighlighted(hit);
      if (hit) {
        new_hovered = card->folder_id();
        new_insert_index = card->GetDropIndexForScreenPoint(screen_point);
        card->SetReorderDropIndex(new_insert_index);
      } else {
        card->SetReorderDropIndex(std::nullopt);
      }
    }
  }
  hovered_drop_insert_index_ = new_insert_index;
  if (new_hovered != hovered_drop_folder_id_) {
    hovered_drop_folder_id_ = std::move(new_hovered);
    auto_expand_timer_.Stop();
    if (!hovered_drop_folder_id_.empty()) {
      auto_expand_timer_.Start(
          FROM_HERE, base::Milliseconds(350), this,
          &RippleFoldersSectionView::AutoExpandHoveredFolder);
    }
  }
  return !hovered_drop_folder_id_.empty();
}

void RippleFoldersSectionView::AutoExpandHoveredFolder() {
  if (hovered_drop_folder_id_.empty() || !browser_) {
    return;
  }
  PrefService* prefs = browser_->GetProfile()->GetPrefs();
  if (std::optional<Folder> f = GetFolderById(prefs, hovered_drop_folder_id_);
      f && f->collapsed) {
    SetFolderCollapsed(prefs, hovered_drop_folder_id_, false);
  }
}

std::string RippleFoldersSectionView::ConsumeHoveredDropFolderId(
    std::optional<size_t>* insert_index) {
  auto_expand_timer_.Stop();
  std::string result = std::move(hovered_drop_folder_id_);
  hovered_drop_folder_id_.clear();
  if (insert_index) {
    *insert_index = hovered_drop_insert_index_;
  }
  hovered_drop_insert_index_.reset();
  for (views::View* child : children()) {
    if (auto* card = views::AsViewClass<RippleFolderCardView>(child)) {
      card->SetDropTargetHighlighted(false);
      card->SetReorderDropIndex(std::nullopt);
    }
  }
  return result;
}

void RippleFoldersSectionView::OnFolderItemDragUpdated(
    const std::string& source_folder_id,
    const std::string& item_id,
    const gfx::Point& screen_point) {
  for (views::View* child : children()) {
    auto* card = views::AsViewClass<RippleFolderCardView>(child);
    if (!card) {
      continue;
    }
    const bool hit = card->GetBoundsInScreen().Contains(screen_point);
    card->SetDropTargetHighlighted(hit && card->folder_id() != source_folder_id);
    card->SetReorderDropIndex(
        hit ? std::make_optional(card->GetDropIndexForScreenPoint(screen_point))
            : std::nullopt);
  }
}

void RippleFoldersSectionView::OnFolderItemDragEnded(
    std::string source_folder_id,
    std::string item_id,
    GURL item_url,
    const gfx::Point& screen_point,
    bool cancelled) {
  std::string target_folder_id;
  std::optional<size_t> reorder_index;
  for (views::View* child : children()) {
    auto* card = views::AsViewClass<RippleFolderCardView>(child);
    if (!card) {
      continue;
    }
    if (!cancelled && card->GetBoundsInScreen().Contains(screen_point)) {
      target_folder_id = card->folder_id();
      reorder_index = card->GetDropIndexForScreenPoint(screen_point);
    }
    card->SetDropTargetHighlighted(false);
    card->SetReorderDropIndex(std::nullopt);
  }
  if (cancelled || !browser_) {
    return;
  }
  PrefService* prefs = browser_->GetProfile()->GetPrefs();
  if (target_folder_id == source_folder_id && reorder_index.has_value()) {
    MoveItemWithinFolder(prefs, source_folder_id, item_id, *reorder_index);
  } else if (!target_folder_id.empty()) {
    MoveItemToFolder(prefs, source_folder_id, target_folder_id, item_id,
                     reorder_index);
  } else {
    // Dragged outside all folders -> move out to Today tab list.
    std::vector<FolderItem> split_items;
    if (std::optional<Folder> src_folder =
            GetFolderById(prefs, source_folder_id)) {
      std::string split_id;
      for (const FolderItem& fi : src_folder->items) {
        if (fi.id == item_id) {
          split_id = fi.split_id;
          break;
        }
      }
      if (!split_id.empty()) {
        for (const FolderItem& fi : src_folder->items) {
          if (fi.split_id == split_id) {
            split_items.push_back(fi);
          }
        }
      }
    }
    if (split_items.size() >= 2) {
      MoveFolderSplitOutToToday(
          browser_, source_folder_id, split_items,
          base::BindRepeating(&RippleFoldersSectionView::NotifyLayoutChanged,
                              base::Unretained(this)));
    } else {
      MoveFolderItemOutToToday(
          browser_, source_folder_id, item_id, item_url,
          base::BindRepeating(&RippleFoldersSectionView::NotifyLayoutChanged,
                              base::Unretained(this)));
    }
  }
}

void RippleFoldersSectionView::CloseLiveFolderTabs(
    const std::vector<std::string>& item_ids) {
  base::AutoReset<bool> guard(&suppress_split_removal_, true);
  CloseLiveTabsForItems(browser_, item_ids);
}

void RippleFoldersSectionView::AddedToWidget() {
  Attach();
}

void RippleFoldersSectionView::OnSpacesChanged() {
  ScheduleRebuild();
}

void RippleFoldersSectionView::OnActiveSpaceChanged() {
  ScheduleRebuild();
}

void RippleFoldersSectionView::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (selection.active_tab_changed() ||
      change.type() == TabStripModelChange::kInserted ||
      change.type() == TabStripModelChange::kRemoved ||
      change.type() == TabStripModelChange::kReplaced) {
    UpdateActiveItemVisuals();
  }
}

void RippleFoldersSectionView::OnSplitTabChanged(const SplitTabChange& change) {
  if (!browser_ || !browser_->GetProfile() || !change.model ||
      change.model->closing_all() || browser_->IsDeleteScheduled() ||
      browser_shutdown::HasShutdownStarted()) {
    return;
  }
  PrefService* prefs = browser_->GetProfile()->GetPrefs();
  switch (change.type) {
    case SplitTabChange::Type::kAdded: {
      const auto* added = change.GetAddedChange();
      if (!added ||
          added->reason() ==
              SplitTabChange::SplitTabAddReason::kInsertedFromAnotherTabstrip) {
        return;
      }
      std::string target_folder_id;
      for (const auto& [tab, idx] : added->tabs()) {
        if (!tab || !tab->GetContents()) {
          continue;
        }
        std::string item_id = GetWebContentsFolderItemId(tab->GetContents());
        if (!item_id.empty() &&
            FindFolderItemLocation(prefs, item_id, &target_folder_id)) {
          break;
        }
      }
      if (target_folder_id.empty()) {
        return;
      }
      const std::string split_id_str = change.split_id.ToString();
      std::vector<std::string> ordered_item_ids;
      bool added_new = false;
      for (const auto& [tab, idx] : added->tabs()) {
        content::WebContents* wc = tab ? tab->GetContents() : nullptr;
        if (!wc) {
          continue;
        }
        std::string item_id = GetWebContentsFolderItemId(wc);
        std::string existing_folder_id;
        if (!item_id.empty() &&
            FindFolderItemLocation(prefs, item_id, &existing_folder_id)) {
          if (existing_folder_id != target_folder_id) {
            MoveItemToFolder(prefs, existing_folder_id, target_folder_id,
                             item_id);
          }
          ordered_item_ids.push_back(item_id);
        } else {
          std::string new_id = AddItemToFolder(
              prefs, target_folder_id, wc->GetVisibleURL(), wc->GetTitle(),
              /*group_id=*/{}, /*group_title=*/{}, SK_ColorTRANSPARENT,
              split_id_str);
          if (!new_id.empty()) {
            SetWebContentsFolderItemId(wc, new_id);
            ordered_item_ids.push_back(new_id);
            added_new = true;
          }
        }
      }
      if (ordered_item_ids.size() >= 2) {
        SetFolderItemsSplitId(prefs, target_folder_id, ordered_item_ids,
                              split_id_str);
      }
      if (added_new) {
        NotifyLayoutChanged();
      }
      break;
    }
    case SplitTabChange::Type::kContentsChanged: {
      const auto* changed = change.GetContentsChange();
      if (!changed) {
        return;
      }
      std::string target_folder_id;
      std::vector<std::string> ordered_item_ids;
      for (const auto& [tab, idx] : changed->new_tabs()) {
        content::WebContents* wc = tab ? tab->GetContents() : nullptr;
        if (!wc) {
          continue;
        }
        std::string item_id = GetWebContentsFolderItemId(wc);
        std::string fid;
        if (item_id.empty() || !FindFolderItemLocation(prefs, item_id, &fid)) {
          return;
        }
        if (target_folder_id.empty()) {
          target_folder_id = fid;
        } else if (fid != target_folder_id) {
          return;
        }
        ordered_item_ids.push_back(item_id);
      }
      if (!target_folder_id.empty() && ordered_item_ids.size() >= 2) {
        SetFolderItemsSplitId(prefs, target_folder_id, ordered_item_ids,
                              change.split_id.ToString());
      }
      break;
    }
    case SplitTabChange::Type::kRemoved: {
      if (suppress_split_removal_) {
        return;
      }
      const auto* removed = change.GetRemovedChange();
      if (!removed ||
          removed->reason() ==
              SplitTabChange::SplitTabRemoveReason::kDetachedToAnotherTabstrip) {
        return;
      }
      ClearFolderSplitId(prefs, std::string(), change.split_id.ToString());
      break;
    }
    case SplitTabChange::Type::kVisualsChanged:
      break;
  }
}

void RippleFoldersSectionView::Attach() {
  if (!pref_change_registrar_.prefs() && browser_) {
    pref_change_registrar_.Init(browser_->GetProfile()->GetPrefs());
    pref_change_registrar_.Add(
        kFoldersPref,
        base::BindRepeating(&RippleFoldersSectionView::ScheduleRebuild,
                            weak_factory_.GetWeakPtr()));
    if (TabStripModel* model = browser_->GetTabStripModel()) {
      model->AddObserver(this);
    }
  }
  if (!controller_ && browser_) {
    if (RippleSpaceController* controller =
            RippleSpaceController::From(browser_)) {
      controller_ = controller->GetWeakPtr();
      controller->AddObserver(this);
    }
  }
  Rebuild();
}

void RippleFoldersSectionView::UpdateActiveItemVisuals() {
  std::string active_item_id;
  std::set<std::string> open_item_ids;
  if (browser_ && browser_->GetTabStripModel()) {
    TabStripModel* model = browser_->GetTabStripModel();
    active_item_id = GetWebContentsFolderItemId(model->GetActiveWebContents());
    for (int i = 0; i < model->count(); ++i) {
      tabs::TabInterface* tab = model->GetTabAtIndex(i);
      if (tab) {
        std::string id = GetWebContentsFolderItemId(tab->GetContents());
        if (!id.empty()) {
          open_item_ids.insert(std::move(id));
        }
      }
    }
  }
  for (views::View* child : children()) {
    if (auto* card = views::AsViewClass<RippleFolderCardView>(child)) {
      card->UpdateLiveItems(active_item_id, open_item_ids);
    }
  }
}

void RippleFoldersSectionView::NotifyLayoutChanged() {
  UpdateActiveItemVisuals();
  InvalidateLayout();
  if (on_layout_changed_) {
    on_layout_changed_.Run();
  }
}

std::string RippleFoldersSectionView::GetActiveSpaceId() const {
  return ActiveSpaceIdFor(browser_);
}

void RippleFoldersSectionView::ScheduleRebuild() {
  if (rebuild_pending_) {
    return;
  }
  rebuild_pending_ = true;
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&RippleFoldersSectionView::RebuildIfPending,
                                weak_factory_.GetWeakPtr()));
}

void RippleFoldersSectionView::RebuildIfPending() {
  if (!rebuild_pending_) {
    return;
  }
  rebuild_pending_ = false;
  Rebuild();
}

void RippleFoldersSectionView::Rebuild() {
  rebuild_pending_ = false;
  std::vector<Folder> folders;
  if (browser_) {
    folders = GetFoldersForSpace(browser_->GetProfile()->GetPrefs(),
                                 GetActiveSpaceId());
  }

  // If only collapsed flags changed, animate existing folder cards in place
  // instead of recreating them so open/close smoothly slides vertically.
  if (SameStructureIgnoringCollapsed(rendered_folders_, folders)) {
    size_t card_idx = 0;
    for (views::View* child : children()) {
      auto* card = views::AsViewClass<RippleFolderCardView>(child);
      if (card && card_idx < folders.size()) {
        card->SetCollapsedAnimated(folders[card_idx].collapsed);
        ++card_idx;
      }
    }
    rendered_folders_ = std::move(folders);
    return;
  }

  RemoveAllChildViews();
  hovered_drop_folder_id_.clear();
  has_folders_ = !folders.empty();
  for (size_t i = 0; i < folders.size(); ++i) {
    AddChildView(std::make_unique<RippleFolderCardView>(
        browser_, this, folders[i], i, folders.size(),
        base::BindRepeating(&RippleFoldersSectionView::NotifyLayoutChanged,
                            base::Unretained(this)),
        base::BindRepeating(
            [](RippleFoldersSectionView* self,
               const base::RepeatingClosure& on_layout_changed) {
              self->InvalidateLayout();
              if (on_layout_changed) {
                on_layout_changed.Run();
              }
            },
            base::Unretained(this), on_layout_changed_)));
  }
  if (has_folders_) {
    AddChildView(std::make_unique<FolderSectionDivider>());
  }
  rendered_folders_ = std::move(folders);
  UpdateActiveItemVisuals();
  SetVisible(!collapsed_ && has_folders_);
  NotifyLayoutChanged();
}

BEGIN_METADATA(RippleFoldersSectionView)
END_METADATA

}  // namespace ripple
