// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPLIT_PANE_TOOLBAR_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPLIT_PANE_TOOLBAR_H_

#include <memory>

#include "base/memory/raw_ptr.h"
#include "content/public/browser/web_contents_observer.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/view.h"

class BrowserWindowInterface;

namespace views {
class ImageButton;
class Label;
class MenuRunner;
class WebView;
}  // namespace views

namespace ripple {

// Arc-style slim per-pane top toolbar rendered inside each ContentsContainerView
// when the browser is in Split View. Provides per-pane Back/Forward/Reload,
// centered domain display, an Arc-style Split View menu button, and a Close
// pane button.
class RippleSplitPaneToolbar : public views::View,
                               public content::WebContentsObserver,
                               public ui::SimpleMenuModel::Delegate {
  METADATA_HEADER(RippleSplitPaneToolbar, views::View)

 public:
  static constexpr int kHeight = 32;

  RippleSplitPaneToolbar(BrowserWindowInterface* browser,
                         views::WebView* contents_view);
  RippleSplitPaneToolbar(const RippleSplitPaneToolbar&) = delete;
  RippleSplitPaneToolbar& operator=(const RippleSplitPaneToolbar&) = delete;
  ~RippleSplitPaneToolbar() override;

  // Called by ContentsContainerView when split/active state changes or
  // WebContents is attached/updated.
  void UpdateState(bool is_in_split, bool is_active);
  void UpdateContents();
  void SetTopCornerRadii(float upper_left, float upper_right);

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void Layout(PassKey) override;
  void OnPaint(gfx::Canvas* canvas) override;
  void OnThemeChanged() override;
  bool OnMousePressed(const ui::MouseEvent& event) override;
  void OnMouseEntered(const ui::MouseEvent& event) override;
  void OnMouseExited(const ui::MouseEvent& event) override;

  // content::WebContentsObserver:
  void PrimaryPageChanged(content::Page& page) override;
  void DidFinishNavigation(
      content::NavigationHandle* navigation_handle) override;
  void TitleWasSet(content::NavigationEntry* entry) override;
  void WebContentsDestroyed() override;

  // ui::SimpleMenuModel::Delegate:
  bool IsCommandIdEnabled(int command_id) const override;
  void ExecuteCommand(int command_id, int event_flags) override;

 private:
  enum MenuCommandId {
    kMoveLeft = 1,
    kMoveRight = 2,
    kAddRightSplit = 3,
    kAddLeftSplit = 4,
    kSeparateFromSplit = 5,
    kToggleOrientation = 6,
    kCopySplitLinks = 7,
  };

  void UpdateVisuals();
  void ActivatePaneTab();
  void OnBackPressed();
  void OnForwardPressed();
  void OnReloadPressed();
  void OnSplitMenuPressed();
  void OnClosePressed();
  void ReplacePartnerWithNewTab(bool add_on_right);

  int GetPaneTabIndex() const;
  bool IsPaneFirstInSplit() const;
  bool IsStackedLayout() const;

  const raw_ptr<BrowserWindowInterface> browser_;
  const raw_ptr<views::WebView> contents_view_;

  raw_ptr<views::ImageButton> back_button_ = nullptr;
  raw_ptr<views::ImageButton> forward_button_ = nullptr;
  raw_ptr<views::ImageButton> reload_button_ = nullptr;
  raw_ptr<views::Label> domain_label_ = nullptr;
  raw_ptr<views::ImageButton> split_menu_button_ = nullptr;
  raw_ptr<views::ImageButton> close_button_ = nullptr;

  std::unique_ptr<ui::SimpleMenuModel> menu_model_;
  std::unique_ptr<views::MenuRunner> menu_runner_;

  bool is_in_split_ = false;
  bool is_active_ = false;
  bool hovered_ = false;
  float upper_left_radius_ = 0.0f;
  float upper_right_radius_ = 0.0f;
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPLIT_PANE_TOOLBAR_H_
