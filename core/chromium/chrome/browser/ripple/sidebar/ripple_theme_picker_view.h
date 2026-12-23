// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_THEME_PICKER_VIEW_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_THEME_PICKER_VIEW_H_

#include <optional>

#include "base/functional/callback.h"
#include "third_party/skia/include/core/SkColor.h"

class BrowserWindowInterface;

namespace views {
class View;
class Widget;
}  // namespace views

namespace ripple {

// Opens an Arc/Zen-inspired Theme Picker popover anchored to |anchor|:
// - Auto / Light / Dark appearance toggle
// - 2D dot-grid color picker pad with live preview
// - Curated preset color swatches
// - Translucency wave slider (ripple.theme.translucency)
// - Intensity rotary dial (ripple.theme.intensity)
//
// Calls |on_color_changed| live as the user picks/drags colors or resets to
// default (std::nullopt), and |on_color_committed| (when provided) once when
// the user finishes a drag, clicks a swatch, or closes the bubble. Returns the
// created bubble widget (weakly owned by native widget).
views::Widget* ShowThemePickerPopover(
    views::View* anchor,
    BrowserWindowInterface* browser,
    std::optional<SkColor> initial_color,
    base::RepeatingCallback<void(std::optional<SkColor>)> on_color_changed,
    base::RepeatingCallback<void(std::optional<SkColor>)> on_color_committed =
        {});

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_THEME_PICKER_VIEW_H_
