// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_RIPPLE_BACKGROUND_TAB_GUARD_H_
#define CHROME_BROWSER_RIPPLE_RIPPLE_BACKGROUND_TAB_GUARD_H_

namespace content {
class WebContents;
}

namespace ripple {

// Guards user focus by suppressing OS window raise, ActivateContents(), and
// unsolicited popup steals for background agent-owned WebContents.
class RippleBackgroundTabGuard {
 public:
  // Returns true if activation / OS window raise should be suppressed for
  // |contents| because it is a background-locked agent tab.
  static bool ShouldSuppressActivation(const content::WebContents* contents);

  // Returns true if a popup opened from |source_contents| should stay
  // suppressed in the background rather than stealing focus.
  static bool ShouldSuppressPopupRaise(
      const content::WebContents* source_contents);
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_RIPPLE_BACKGROUND_TAB_GUARD_H_
