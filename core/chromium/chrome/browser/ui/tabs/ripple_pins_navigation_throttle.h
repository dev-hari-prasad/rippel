// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TABS_RIPPLE_PINS_NAVIGATION_THROTTLE_H_
#define CHROME_BROWSER_UI_TABS_RIPPLE_PINS_NAVIGATION_THROTTLE_H_

#include "content/public/browser/navigation_throttle.h"

namespace content {
class NavigationThrottleRegistry;
}  // namespace content

namespace ripple_pins {

// Opens navigations from a persistent pin to other origins in a new tab;
// redirects stay in the pin. Also replaces the reload of a reactivated pin's
// last page with its pinned URL.
class RipplePinsNavigationThrottle : public content::NavigationThrottle {
 public:
  static void MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry);

  explicit RipplePinsNavigationThrottle(
      content::NavigationThrottleRegistry& registry);
  RipplePinsNavigationThrottle(const RipplePinsNavigationThrottle&) = delete;
  RipplePinsNavigationThrottle& operator=(const RipplePinsNavigationThrottle&) =
      delete;
  ~RipplePinsNavigationThrottle() override;

  // content::NavigationThrottle:
  ThrottleCheckResult WillStartRequest() override;
  ThrottleCheckResult WillCommitWithoutUrlLoader() override;
  const char* GetNameForLogging() override;
};

}  // namespace ripple_pins

#endif  // CHROME_BROWSER_UI_TABS_RIPPLE_PINS_NAVIGATION_THROTTLE_H_
