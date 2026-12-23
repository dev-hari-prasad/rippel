// Copyright 2025 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/webui/onboarding/onboarding_page_ui.h"

#include "base/feature_list.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui/favicon_source.h"
#include "chrome/browser/ui/webui/onboarding/onboarding_handler.h"
#include "chrome/browser/ui/webui/settings/brave_import_data_handler.h"
#include "chrome/browser/ui/webui/settings/search_engines_handler.h"
#include "chrome/browser/ui/webui/settings/settings_default_browser_handler.h"
#include "chrome/common/webui_url_constants.h"
#include "components/favicon_base/favicon_url_parser.h"
#include "components/ripple_onboarding/grit/ripple_onboarding_resources.h"
#include "components/ripple_onboarding/grit/ripple_onboarding_resources_map.h"
#include "components/push_messaging/push_messaging_features.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui_data_source.h"
#include "services/network/public/mojom/content_security_policy.mojom.h"
#include "ui/webui/webui_util.h"

#if BUILDFLAG(IS_MAC)
#include "base/mac/mac_util.h"
#endif

RippleOnboardingPage::RippleOnboardingPage(content::WebUI* web_ui)
    : WebUIController(web_ui) {
  content::BrowserContext* browser_context =
      web_ui->GetWebContents()->GetBrowserContext();
  Profile* profile = Profile::FromBrowserContext(browser_context);
  content::WebUIDataSource* source =
      content::WebUIDataSource::CreateAndAdd(profile, chrome::kRippleSetupHost);

  // The page is agent-ui/src/onboarding (Preact), built by
  // `npm run build:onboarding` into //components/ripple_onboarding. It brings
  // its own strings and talks to the handlers below through chrome.send.
  webui::SetupWebUIDataSource(source, kRippleOnboardingResources,
                              IDR_RIPPLE_ONBOARDING_HTML);
  source->AddBoolean("webPushAvailable",
                     base::FeatureList::IsEnabled(features::kRippleWebPush));

#if BUILDFLAG(IS_MAC)
  source->AddBoolean("showMacImportPermissionNotice",
                     base::mac::MacOSMajorVersion() >= 27);
#endif

  // Site icons for the "Pin the apps you live in" grid, filled in by the
  // history import.
  source->DisableTrustedTypesCSP();
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::ScriptSrc,
      "script-src chrome://resources 'self';");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::StyleSrc,
      "style-src chrome://resources 'self' 'unsafe-inline';");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::FontSrc,
      "font-src 'self' data:;");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::ImgSrc,
      "img-src 'self' chrome://resources chrome://theme chrome://favicon2 "
      "data:;");
  content::URLDataSource::Add(
      profile, std::make_unique<FaviconSource>(
                   profile, chrome::FaviconUrlFormat::kFavicon2));

  web_ui->AddMessageHandler(
      std::make_unique<OnboardingMessageHandler>(browser_context));
  web_ui->AddMessageHandler(
      std::make_unique<settings::SearchEnginesHandler>(profile));
  web_ui->AddMessageHandler(
      std::make_unique<settings::DefaultBrowserHandler>());
  web_ui->AddMessageHandler(
      std::make_unique<settings::BraveImportDataHandler>());
}

RippleOnboardingPage::~RippleOnboardingPage() = default;
