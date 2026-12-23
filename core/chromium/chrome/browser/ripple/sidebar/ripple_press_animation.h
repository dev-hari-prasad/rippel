// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_PRESS_ANIMATION_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_PRESS_ANIMATION_H_

namespace views {
class View;
}  // namespace views

namespace ripple {

// Applies Zen Browser's tactile press scale micro-interaction (`scale: 0.985`,
// 100ms ease) using a GPU-composited layer transform centered on `view`.
void ApplyZenPressScale(views::View* view, bool pressed, float scale = 0.985f);

// Runs Zen Browser's tab open pop-in animation (`ZenVerticalTabsManager.mjs`:
// opacity 0->1, scale 0.95->1.0, 220ms ease-out).
void AnimateZenTabOpen(views::View* view);

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_PRESS_ANIMATION_H_
