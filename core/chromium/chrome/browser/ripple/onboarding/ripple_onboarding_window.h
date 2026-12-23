// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_ONBOARDING_RIPPLE_ONBOARDING_WINDOW_H_
#define CHROME_BROWSER_RIPPLE_ONBOARDING_RIPPLE_ONBOARDING_WINDOW_H_

#include <string>
#include <vector>

#include "url/gurl.h"

class BrowserWindowInterface;

namespace content {
class WebContents;
}  // namespace content

namespace ripple {

// The first-run popup: a frameless, rounded window that floats over the
// first browser window and hosts chrome://setup (the Preact page built from
// agent-ui/src/onboarding). The browser underneath shows its normal New Tab
// page, so the popup reads as part of the browser rather than a web page.

// Shows the popup over `browser` unless onboarding was already completed,
// the profile is off the record, or --no-first-run was passed. Safe to call
// on every launch.
void MaybeShowOnboarding(BrowserWindowInterface* browser);

// What the user chose, applied by FinishOnboarding().
struct OnboardingChoices {
  OnboardingChoices();
  OnboardingChoices(OnboardingChoices&&);
  OnboardingChoices& operator=(OnboardingChoices&&);
  ~OnboardingChoices();

  // Sites to pin as sidebar Favorites.
  std::vector<GURL> pinned;
  // NTP model id the New Tab composer starts on (agent-ui NTP_MODELS).
  std::string agent_model;
};

// Called from chrome://setup when the user presses the last button. Marks
// onboarding complete, pins the chosen Favorites in the browser behind the
// popup, hands the agent choice to the New Tab page and closes the popup.
// `contents` is the popup's WebContents; anything else is ignored.
void FinishOnboarding(content::WebContents* contents,
                      OnboardingChoices choices);

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_ONBOARDING_RIPPLE_ONBOARDING_WINDOW_H_
