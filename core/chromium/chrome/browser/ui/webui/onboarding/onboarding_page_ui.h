// Copyright 2025 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_WEBUI_ONBOARDING_ONBOARDING_PAGE_UI_H_
#define CHROME_BROWSER_UI_WEBUI_ONBOARDING_ONBOARDING_PAGE_UI_H_

#include "chrome/common/webui_url_constants.h"
#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/webui_config.h"

class RippleOnboardingPage;

class RippleOnboardingPageConfig
    : public content::DefaultWebUIConfig<RippleOnboardingPage> {
 public:
  RippleOnboardingPageConfig()
      : DefaultWebUIConfig(content::kChromeUIScheme, chrome::kRippleSetupHost) {
  }
};

class RippleOnboardingPage : public content::WebUIController {
 public:
  explicit RippleOnboardingPage(content::WebUI* web_ui);

  RippleOnboardingPage(const RippleOnboardingPage&) = delete;
  RippleOnboardingPage& operator=(const RippleOnboardingPage&) = delete;
  ~RippleOnboardingPage() override;
};

#endif  // CHROME_BROWSER_UI_WEBUI_ONBOARDING_ONBOARDING_PAGE_UI_H_
