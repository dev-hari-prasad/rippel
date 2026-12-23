// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACES_BAR_VIEW_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACES_BAR_VIEW_H_

#include <memory>

#include "base/memory/raw_ptr.h"
#include "chrome/browser/ripple/sidebar/ripple_space_controller.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/view.h"

namespace views {
class MenuRunner;
class Widget;
}

class BrowserWindowInterface;

namespace views {
class BoxLayout;
class ImageButton;
}  // namespace views

namespace ripple {

// Confirmation modal when deleting a Space.
void ShowDeleteSpaceDialog(views::Widget* widget,
                           RippleSpaceController* controller,
                           const Space& space);

// The bottom bar of the Ripple sidebar:
//
//   expanded:  [home] [o] [O] [o] ...................... [*]
//   collapsed: one column of Space buttons
//
// Each Space button switches the window to that Space. The bar owns the
// window's RippleSpaceController.
class RippleSpacesBarView : public views::View,
                            public RippleSpaceController::Observer,
                            public views::ContextMenuController,
                            public ui::SimpleMenuModel::Delegate {
  METADATA_HEADER(RippleSpacesBarView, views::View)

 public:
  explicit RippleSpacesBarView(BrowserWindowInterface* browser);
  RippleSpacesBarView(const RippleSpacesBarView&) = delete;
  RippleSpacesBarView& operator=(const RippleSpacesBarView&) = delete;
  ~RippleSpacesBarView() override;

  // Lays the strip out in a row when expanded and a column when collapsed.
  void SetCollapsed(bool collapsed);

  RippleSpaceController* controller() { return controller_.get(); }

  // RippleSpaceController::Observer:
  void OnSpacesChanged() override;
  void OnActiveSpaceChanged() override;

  // views::View:
  void AddedToWidget() override;

 private:
  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(
      views::View* source,
      const gfx::Point& point,
      ui::mojom::MenuSourceType source_type) override;
  // ui::SimpleMenuModel::Delegate:
  void ExecuteCommand(int command_id, int event_flags) override;

  Space menu_space_;
  std::unique_ptr<ui::SimpleMenuModel> menu_model_;
  std::unique_ptr<views::MenuRunner> menu_runner_;

  void RebuildSpaceButtons();
  void UpdateActiveButton();
  void ShowUniversalSearch();

  const raw_ptr<BrowserWindowInterface> browser_;
  std::unique_ptr<RippleSpaceController> controller_;

  raw_ptr<views::BoxLayout> layout_ = nullptr;
  raw_ptr<views::View> spaces_container_ = nullptr;
  raw_ptr<views::BoxLayout> spaces_layout_ = nullptr;
  raw_ptr<views::ImageButton> new_space_button_ = nullptr;

  bool collapsed_ = false;
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACES_BAR_VIEW_H_
