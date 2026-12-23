// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_PINNED_TAB_STATE_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_PINNED_TAB_STATE_H_

#include "url/gurl.h"

namespace content {
class WebContents;
}  // namespace content

namespace ripple {

// Stores the initial URL a tab was pinned at (matching Zen's
// ZenPinnedTabManager), enabling "Reset to Pinned URL" and "Replace Pinned
// URL" when a pinned tab navigates away from its pinned destination.
void SetPinnedTabUrl(content::WebContents* contents, const GURL& url);
GURL GetPinnedTabUrl(const content::WebContents* contents);
void ClearPinnedTabUrl(content::WebContents* contents);

// Returns true when `contents` has a recorded pinned URL that differs from
// its current visible URL.
bool HasPinnedTabUrlChanged(content::WebContents* contents);

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_PINNED_TAB_STATE_H_
