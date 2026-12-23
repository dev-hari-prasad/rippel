// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/ripple/native_frame_materials.h"

#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/ui_features.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace ripple {

bool ShouldUseNativeFrameMaterials(const BrowserView* browser_view) {
  if (!features::RippleNativeFrameAvailable() || !browser_view) {
    return false;
  }

  // Web app windows use their app-defined frame appearance.
  if (browser_view->GetIsWebAppType() ||
      !PlatformSupportsNativeFrameMaterials(*browser_view)) {
    return false;
  }

  const Profile* profile = browser_view->GetProfile();
  return profile &&
         profile->GetPrefs()->GetBoolean(prefs::kRippleNativeFrameMaterials);
}

bool ShouldUseNativeFrameMaterials(const BrowserWindowInterface* browser) {
  return ShouldUseNativeFrameMaterials(
      browser ? BrowserView::GetBrowserViewForBrowser(browser) : nullptr);
}

bool ShouldUseNativeFrameMaterials(const views::View* view) {
  const views::Widget* widget = view ? view->GetWidget() : nullptr;
  return ShouldUseNativeFrameMaterials(
      widget ? BrowserView::GetBrowserViewForNativeWindow(
                   widget->GetNativeWindow())
             : nullptr);
}

bool PlatformSupportsNativeFrameMaterials(const BrowserView& browser_view) {
#if BUILDFLAG(IS_MAC)
  return true;
#else
  // Enabled by the platform that implements the material.
  return false;
#endif
}

}  // namespace ripple
