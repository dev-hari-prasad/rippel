// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/onboarding/ripple_app_ranker.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "base/strings/string_util.h"
#include "net/base/url_util.h"

namespace ripple {

namespace {

constexpr double kHalfLifeDays = 21.0;
constexpr int kMinVisits = 3;

// The site key: the host without a leading "www.".
std::string SiteKey(const GURL& url) {
  std::string_view host = url.host();
  if (host.starts_with("www.")) {
    host.remove_prefix(4);
  }
  return std::string(host);
}

bool IsCandidate(const GURL& url) {
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() ||
      url.HostIsIPAddress() || net::IsLocalhost(url)) {
    return false;
  }
  const std::string_view host = url.host();
  for (std::string_view prefix : {"accounts.", "login.", "auth.", "sso."}) {
    if (host.starts_with(prefix)) {
      return false;
    }
  }
  return true;
}

bool LooksLikeSearchResults(const GURL& url) {
  if (url.path().starts_with("/search")) {
    return true;
  }
  const std::string_view query = url.query();
  return query.starts_with("q=") || query.find("&q=") != std::string::npos;
}

struct Site {
  GURL root;  // Origin of the site's most visited page.
  int root_visits = -1;
  double score = 0;
  int pages = 0;
  int search_pages = 0;
  int visits = 0;
};

}  // namespace

std::vector<GURL> RankWebApps(base::span<const VisitedPage> history,
                              base::span<const GURL> bookmarks,
                              base::Time now,
                              size_t max_apps) {
  std::unordered_map<std::string, Site> sites;
  sites.reserve(history.size());
  for (const VisitedPage& page : history) {
    if (!IsCandidate(page.url) || page.visit_count <= 0) {
      continue;
    }
    Site& site = sites[SiteKey(page.url)];
    const double days =
        std::max(0.0, (now - page.last_visit).InSecondsF() / 86400.0);
    site.score += page.visit_count * std::exp2(-days / kHalfLifeDays);
    site.visits += page.visit_count;
    site.pages += 1;
    site.search_pages += LooksLikeSearchResults(page.url) ? 1 : 0;
    if (page.visit_count > site.root_visits) {
      site.root_visits = page.visit_count;
      site.root = page.url.GetWithEmptyPath();
    }
  }

  struct Ranked {
    double score;
    GURL root;
    std::string key;
  };
  std::vector<Ranked> ranked;
  ranked.reserve(sites.size());
  for (auto& [key, site] : sites) {
    if (site.visits < kMinVisits || site.search_pages * 2 >= site.pages) {
      continue;
    }
    ranked.push_back({site.score + 2.0 * std::log2(1.0 + site.pages),
                      std::move(site.root), key});
  }
  std::sort(ranked.begin(), ranked.end(),
            [](const Ranked& a, const Ranked& b) {
              return a.score != b.score ? a.score > b.score : a.key < b.key;
            });

  std::vector<GURL> apps;
  std::unordered_set<std::string> taken;
  for (Ranked& r : ranked) {
    if (apps.size() >= max_apps) {
      return apps;
    }
    taken.insert(r.key);
    apps.push_back(std::move(r.root));
  }

  // Not enough history: fill up from bookmarks, most bookmarked site first.
  std::unordered_map<std::string, std::pair<int, GURL>> marked;
  for (const GURL& url : bookmarks) {
    if (!IsCandidate(url) || LooksLikeSearchResults(url)) {
      continue;
    }
    std::string key = SiteKey(url);
    if (taken.contains(key)) {
      continue;
    }
    auto& [count, root] = marked[key];
    if (count++ == 0) {
      root = url.GetWithEmptyPath();
    }
  }
  std::vector<std::pair<int, std::pair<std::string, GURL>>> by_count;
  by_count.reserve(marked.size());
  for (auto& [key, value] : marked) {
    by_count.push_back({value.first, {key, std::move(value.second)}});
  }
  std::sort(by_count.begin(), by_count.end(), [](const auto& a, const auto& b) {
    return a.first != b.first ? a.first > b.first
                              : a.second.first < b.second.first;
  });
  for (auto& entry : by_count) {
    if (apps.size() >= max_apps) {
      break;
    }
    apps.push_back(std::move(entry.second.second));
  }
  return apps;
}

}  // namespace ripple
