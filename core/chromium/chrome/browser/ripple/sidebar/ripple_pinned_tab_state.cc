// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_pinned_tab_state.h"

#include <memory>

#include "base/supports_user_data.h"
#include "content/public/browser/web_contents.h"

namespace ripple {

namespace {

constexpr char kPinnedTabUrlUserDataKey[] = "ripple_pinned_tab_url";

class PinnedTabUrlUserData : public base::SupportsUserData::Data {
 public:
  explicit PinnedTabUrlUserData(const GURL& url) : url_(url) {}
  const GURL& url() const { return url_; }

 private:
  GURL url_;
};

}  // namespace

void SetPinnedTabUrl(content::WebContents* contents, const GURL& url) {
  if (!contents) {
    return;
  }
  if (!url.is_valid()) {
    contents->RemoveUserData(kPinnedTabUrlUserDataKey);
    return;
  }
  contents->SetUserData(kPinnedTabUrlUserDataKey,
                        std::make_unique<PinnedTabUrlUserData>(url));
}

GURL GetPinnedTabUrl(const content::WebContents* contents) {
  if (!contents) {
    return GURL();
  }
  auto* data = static_cast<const PinnedTabUrlUserData*>(
      contents->GetUserData(kPinnedTabUrlUserDataKey));
  return data ? data->url() : GURL();
}

void ClearPinnedTabUrl(content::WebContents* contents) {
  if (contents) {
    contents->RemoveUserData(kPinnedTabUrlUserDataKey);
  }
}

bool HasPinnedTabUrlChanged(content::WebContents* contents) {
  if (!contents) {
    return false;
  }
  const GURL pinned = GetPinnedTabUrl(contents);
  if (!pinned.is_valid()) {
    return false;
  }
  const GURL& current = contents->GetLastCommittedURL();
  if (!current.is_valid()) {
    return false;
  }
  GURL::Replacements strip_ref;
  strip_ref.ClearRef();
  return current.ReplaceComponents(strip_ref) !=
         pinned.ReplaceComponents(strip_ref);
}

}  // namespace ripple
