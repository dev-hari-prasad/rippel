// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_CREATE_SPACE_VIEW_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_CREATE_SPACE_VIEW_H_

#include <optional>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/ripple/sidebar/ripple_space_controller.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/view.h"

class BrowserWindowInterface;

namespace views {
class Label;
class Textfield;
class Widget;
}  // namespace views

namespace ripple {

// Arc-style inline "Create a Space" (or "Edit Space") panel that takes over
// the sidebar during Space creation, with icon picker, Profile info tooltip,
// live-preview Theme Picker popover, and primary Create/Cancel footer.
class RippleCreateSpaceView : public views::View,
                              public views::TextfieldController {
  METADATA_HEADER(RippleCreateSpaceView, views::View)

 public:
  RippleCreateSpaceView(BrowserWindowInterface* browser,
                        RippleSpaceController* controller,
                        std::optional<Space> edit_space,
                        base::RepeatingClosure on_done);
  RippleCreateSpaceView(const RippleCreateSpaceView&) = delete;
  RippleCreateSpaceView& operator=(const RippleCreateSpaceView&) = delete;
  ~RippleCreateSpaceView() override;

  void FocusNameField();

  // views::View:
  void OnThemeChanged() override;
  bool AcceleratorPressed(const ui::Accelerator& accelerator) override;

  // views::TextfieldController:
  void ContentsChanged(views::Textfield* sender,
                       const std::u16string& new_contents) override;
  bool HandleKeyEvent(views::Textfield* sender,
                      const ui::KeyEvent& key_event) override;

 private:
  void OpenIconPicker();
  void OpenThemePicker();
  void ShowProfileInfo();
  void OnPreviewColorChanged(std::optional<SkColor> color);
  void Submit();
  void Cancel();
  void ClosePopovers();
  void ApplyPreviewTint(std::optional<SkColor> color);

  const raw_ptr<BrowserWindowInterface> browser_;
  base::WeakPtr<RippleSpaceController> controller_;
  const std::optional<Space> edit_space_;
  base::RepeatingClosure on_done_;

  std::string icon_;
  bool icon_chosen_ = false;
  bool submitted_ = false;
  std::optional<SkColor> color_;

  raw_ptr<views::Label> title_label_ = nullptr;
  raw_ptr<views::Label> subtitle_label_ = nullptr;
  raw_ptr<views::View> icon_button_ = nullptr;
  raw_ptr<views::Textfield> name_field_ = nullptr;
  raw_ptr<views::View> theme_row_ = nullptr;
  raw_ptr<views::View> info_button_ = nullptr;
  raw_ptr<views::View> create_button_ = nullptr;
  raw_ptr<views::View> cancel_button_ = nullptr;

  base::WeakPtr<views::Widget> icon_widget_;
  base::WeakPtr<views::Widget> theme_widget_;
  base::WeakPtr<views::Widget> info_widget_;
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_CREATE_SPACE_VIEW_H_
