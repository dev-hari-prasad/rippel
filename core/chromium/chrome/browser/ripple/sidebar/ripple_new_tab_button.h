// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_NEW_TAB_BUTTON_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_NEW_TAB_BUTTON_H_

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_observer.h"

class BrowserWindowInterface;

namespace views {
class ImageView;
class Label;
}  // namespace views

namespace ripple {

// Zen-style "+ New Tab" row positioned at the TOP of the unpinned tab list
// (right below the Clear divider, above Today tabs), with tactile 0.985 press
// scale animation and zero box-shadow.
class RippleNewTabButton : public views::Button, public views::WidgetObserver {
  METADATA_HEADER(RippleNewTabButton, views::Button)

 public:
  explicit RippleNewTabButton(BrowserWindowInterface* browser);
  RippleNewTabButton(const RippleNewTabButton&) = delete;
  RippleNewTabButton& operator=(const RippleNewTabButton&) = delete;
  ~RippleNewTabButton() override;

  void SetCollapsed(bool collapsed);

  // views::Button:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void AddedToWidget() override;
  void RemovedFromWidget() override;
  void OnThemeChanged() override;
  void PaintButtonContents(gfx::Canvas* canvas) override;
  void StateChanged(ButtonState old_state) override;

  // views::WidgetObserver:
  void OnWidgetActivationChanged(views::Widget* widget, bool active) override;

 private:
  void UpdateColors();

  raw_ptr<BrowserWindowInterface> browser_;
  bool collapsed_ = false;
  base::ScopedObservation<views::Widget, views::WidgetObserver>
      widget_observation_{this};
  raw_ptr<views::ImageView> icon_ = nullptr;
  raw_ptr<views::Label> label_ = nullptr;
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_NEW_TAB_BUTTON_H_
