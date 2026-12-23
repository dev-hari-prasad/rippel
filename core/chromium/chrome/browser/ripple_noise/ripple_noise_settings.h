// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_NOISE_RIPPLE_NOISE_SETTINGS_H_
#define CHROME_BROWSER_RIPPLE_NOISE_RIPPLE_NOISE_SETTINGS_H_

class GURL;

namespace content {
class BrowserContext;
}

namespace ripple_noise {

enum class RippleNoiseState {
  kUnavailable,
  kGloballyDisabled,
  kDisabledForSite,
  kEnabled,
};

RippleNoiseState GetRippleNoiseState(
    content::BrowserContext* browser_context,
    const GURL& url);

bool IsRippleNoiseEnabled(content::BrowserContext* browser_context,
                          const GURL& url);

bool CanSetRippleNoiseForOrigin(const GURL& url);

void SetRippleNoiseEnabledForOrigin(content::BrowserContext* browser_context,
                                    const GURL& url,
                                    bool enabled);

}  // namespace ripple_noise

#endif  // CHROME_BROWSER_RIPPLE_NOISE_RIPPLE_NOISE_SETTINGS_H_
