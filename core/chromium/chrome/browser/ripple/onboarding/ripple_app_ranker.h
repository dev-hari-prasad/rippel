// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_ONBOARDING_RIPPLE_APP_RANKER_H_
#define CHROME_BROWSER_RIPPLE_ONBOARDING_RIPPLE_APP_RANKER_H_

#include <cstddef>
#include <vector>

#include "base/containers/span.h"
#include "base/time/time.h"
#include "url/gurl.h"

namespace ripple {

// One page from history, as the history service reports it.
struct VisitedPage {
  GURL url;
  int visit_count = 0;
  base::Time last_visit;
};

// Picks the web apps someone lives in, for the "Pin your apps" step.
//
// Pages are grouped by site (host without "www."). From history, a site
// scores the sum of its pages' visits, each weighted by how recently it was
// last visited (half-life three weeks), plus a bonus for having many
// distinct pages, which is what apps (an inbox, a board, a doc editor) look
// like next to sites visited once from a link. Sites from bookmarks rank
// after every site from history, by how many bookmarks they hold.
//
// Skipped: non-web schemes, localhost and IP addresses, sign-in hosts
// (accounts., login., auth., sso.), and sites whose pages are mostly search
// results (search engines are already one keystroke away).
//
// Returns at most `max_apps` site roots (e.g. https://mail.google.com/),
// best first. A single linear pass over the input; no I/O.
std::vector<GURL> RankWebApps(base::span<const VisitedPage> history,
                              base::span<const GURL> bookmarks,
                              base::Time now,
                              size_t max_apps);

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_ONBOARDING_RIPPLE_APP_RANKER_H_
