// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#import "chrome/browser/ui/views/ripple/native_frame_materials_mac.h"

#include <algorithm>
#include <cmath>

#include "base/apple/foundation_util.h"

namespace ripple {
namespace {

// Balanced frosted glass: keep translucency noticeably calmer than raw HUD/Menu
// materials (never removing vibrancy completely), scaled by `translucency` [0..1].
NSVisualEffectMaterial GetFrameMaterial(bool is_dark) {
  return is_dark ? NSVisualEffectMaterialHUDWindow
                 : NSVisualEffectMaterialMenu;
}

CGFloat GetFrameMaterialNeutralOverlayAlpha(bool is_dark, double translucency) {
  const double t = std::clamp(translucency, 0.0, 1.0);
  const double opaque = is_dark ? 0.38 : 0.34;
  const double airy = 0.0;
  return std::lerp(opaque, airy, t);
}

CGFloat GetFrameMaterialThemeTintOverlayAlpha(bool is_dark, double translucency) {
  const double t = std::clamp(translucency, 0.0, 1.0);
  // Glass 0 is a plain, fully opaque theme colour (no frosted blur showing
  // through); higher values fade toward the airy frosted look.
  const double rich = 1.0;
  const double light = is_dark ? 0.16 : 0.26;
  return std::lerp(rich, light, t);
}

NSColor* GetFrameMaterialNeutralOverlayColor(bool is_dark,
                                             double translucency) {
  const CGFloat component = is_dark ? 0.07 : 0.96;
  return [NSColor
      colorWithSRGBRed:component
                 green:component
                  blue:component
                 alpha:GetFrameMaterialNeutralOverlayAlpha(is_dark,
                                                           translucency)];
}

// Applies the browser theme color over the black/white neutral overlay while
// keeping enough translucency for AppKit's material effect to show through.
NSColor* GetFrameMaterialThemeTintOverlayColor(SkColor theme_color,
                                               bool is_dark,
                                               double translucency) {
  const CGFloat red = SkColorGetR(theme_color) / 255.0;
  const CGFloat green = SkColorGetG(theme_color) / 255.0;
  const CGFloat blue = SkColorGetB(theme_color) / 255.0;
  return [NSColor
      colorWithSRGBRed:red
                 green:green
                  blue:blue
                 alpha:GetFrameMaterialThemeTintOverlayAlpha(is_dark,
                                                             translucency)];
}

NSView* CreateFrameMaterialTintView(NSRect frame, NSColor* color) {
  NSView* tint_view = [[NSView alloc] initWithFrame:frame];
  tint_view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  tint_view.wantsLayer = YES;
  tint_view.layer.backgroundColor = [color CGColor];
  return tint_view;
}

}  // namespace
}  // namespace ripple

// NSVisualEffectView intercepts hit testing even when added below the
// WebContents NSViews. Returning nil here lets clicks pass through to the
// sibling subviews that are supposed to receive them.
@interface RippleFrameMaterialBackgroundView : NSVisualEffectView
@property(nonatomic, strong) NSView* neutralOverlay;
@property(nonatomic, strong) NSView* themeTintOverlay;
@end

@implementation RippleFrameMaterialBackgroundView

@synthesize neutralOverlay = _neutralOverlay;
@synthesize themeTintOverlay = _themeTintOverlay;

- (NSView*)hitTest:(NSPoint)point {
  return nil;
}
@end

namespace ripple {

NSView* CreateNativeFrameMaterialBackgroundView(NSRect frame) {
  RippleFrameMaterialBackgroundView* material_view =
      [[RippleFrameMaterialBackgroundView alloc] initWithFrame:frame];
  material_view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  material_view.blendingMode = NSVisualEffectBlendingModeBehindWindow;
  material_view.state = NSVisualEffectStateActive;

  material_view.neutralOverlay =
      CreateFrameMaterialTintView(material_view.bounds, [NSColor clearColor]);
  [material_view addSubview:material_view.neutralOverlay];
  material_view.themeTintOverlay =
      CreateFrameMaterialTintView(material_view.bounds, [NSColor clearColor]);
  [material_view addSubview:material_view.themeTintOverlay];
  return material_view;
}

void UpdateNativeFrameMaterialBackgroundView(
    NSView* background_view,
    ui::ColorProviderKey::ColorMode color_mode,
    SkColor theme_color,
    double translucency) {
  auto* material_view =
      base::apple::ObjCCastStrict<RippleFrameMaterialBackgroundView>(
          background_view);
  const bool is_dark = color_mode == ui::ColorProviderKey::ColorMode::kDark;
  material_view.material = GetFrameMaterial(is_dark);
  material_view.appearance =
      [NSAppearance appearanceNamed:is_dark ? NSAppearanceNameVibrantDark
                                            : NSAppearanceNameVibrantLight];
  material_view.neutralOverlay.layer.backgroundColor =
      GetFrameMaterialNeutralOverlayColor(is_dark, translucency).CGColor;
  material_view.themeTintOverlay.layer.backgroundColor =
      GetFrameMaterialThemeTintOverlayColor(theme_color, is_dark, translucency)
          .CGColor;
}

}  // namespace ripple
