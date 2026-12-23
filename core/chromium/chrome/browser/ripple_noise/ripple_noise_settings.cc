// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple_noise/ripple_noise_settings.h"

#include "base/feature_list.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/pref_names.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/content_settings.h"
#include "components/content_settings/core/common/content_settings_types.h"
#include "components/prefs/pref_service.h"
#include "third_party/blink/public/common/features.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace ripple_noise {

namespace {

Profile* GetProfile(content::BrowserContext* browser_context) {
  if (!browser_context) {
    return nullptr;
  }
  return Profile::FromBrowserContext(browser_context);
}

}  // namespace

RippleNoiseState GetRippleNoiseState(
    content::BrowserContext* browser_context,
    const GURL& url) {
  if (!base::FeatureList::IsEnabled(blink::features::kRippleNoise)) {
    return RippleNoiseState::kUnavailable;
  }

  Profile* profile = GetProfile(browser_context);
  if (!profile) {
    return RippleNoiseState::kUnavailable;
  }

  if (!profile->GetPrefs()->GetBoolean(prefs::kRippleNoiseEnabled)) {
    return RippleNoiseState::kGloballyDisabled;
  }

  if (!CanSetRippleNoiseForOrigin(url)) {
    return RippleNoiseState::kEnabled;
  }

  HostContentSettingsMap* settings_map =
      HostContentSettingsMapFactory::GetForProfile(profile);
  if (!settings_map) {
    return RippleNoiseState::kEnabled;
  }

  const ContentSetting noise_setting = settings_map->GetContentSetting(
      url, GURL(), ContentSettingsType::RIPPLE_NOISE);
  if (noise_setting == CONTENT_SETTING_BLOCK) {
    return RippleNoiseState::kDisabledForSite;
  }

  return RippleNoiseState::kEnabled;
}

bool IsRippleNoiseEnabled(content::BrowserContext* browser_context,
                          const GURL& url) {
  return GetRippleNoiseState(browser_context, url) ==
         RippleNoiseState::kEnabled;
}

bool CanSetRippleNoiseForOrigin(const GURL& url) {
  return url.is_valid() && url.SchemeIsHTTPOrHTTPS() &&
         !url::Origin::Create(url).opaque();
}

void SetRippleNoiseEnabledForOrigin(content::BrowserContext* browser_context,
                                    const GURL& url,
                                    bool enabled) {
  Profile* profile = GetProfile(browser_context);
  if (!profile || !CanSetRippleNoiseForOrigin(url)) {
    return;
  }

  HostContentSettingsMap* settings_map =
      HostContentSettingsMapFactory::GetForProfile(profile);
  if (!settings_map) {
    return;
  }

  if (!enabled) {
    settings_map->SetNarrowestContentSetting(
        url, GURL(), ContentSettingsType::RIPPLE_NOISE,
        CONTENT_SETTING_BLOCK);
    return;
  }

  settings_map->SetNarrowestContentSetting(
      url, GURL(), ContentSettingsType::RIPPLE_NOISE,
      CONTENT_SETTING_DEFAULT);

  // If a broader exception still applies, override it for this origin only.
  const ContentSetting noise_setting = settings_map->GetContentSetting(
      url, GURL(), ContentSettingsType::RIPPLE_NOISE);
  if (noise_setting == CONTENT_SETTING_BLOCK) {
    settings_map->SetNarrowestContentSetting(
        url, GURL(), ContentSettingsType::RIPPLE_NOISE,
        CONTENT_SETTING_ALLOW);
  }
}

}  // namespace ripple_noise
