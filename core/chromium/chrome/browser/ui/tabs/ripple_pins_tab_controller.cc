// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/tabs/ripple_pins_tab_controller.h"

#include <utility>

#include "base/containers/map_util.h"
#include "base/functional/bind.h"
#include "base/strings/to_string.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/ui/tabs/ripple_pins_service.h"
#include "chrome/browser/ui/tabs/ripple_pins_util.h"
#include "chrome/browser/ui/tabs/pinned_tab_service_factory.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sessions/core/session_id.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"
#include "content/public/common/referrer.h"
#include "ui/base/page_transition_types.h"

namespace ripple_pins {

namespace {

// Session extra data keys.
constexpr char kPinIdKey[] = "ripple.pinned_tab_id";
constexpr char kPinnedUrlKey[] = "ripple.pinned_tab_url";
constexpr char kReturnKey[] = "ripple.pinned_tab_return";

std::string FindValue(const std::map<std::string, std::string>& extra_data,
                      const char* key) {
  const std::string* const value = base::FindOrNull(extra_data, key);
  return value ? *value : std::string();
}

// Carries a restored pin's session extra data until its controller is created.
class RestoredPinState : public content::WebContentsUserData<RestoredPinState> {
 public:
  ~RestoredPinState() override = default;

  const std::map<std::string, std::string>& extra_data() const {
    return extra_data_;
  }

 private:
  friend class content::WebContentsUserData<RestoredPinState>;

  RestoredPinState(content::WebContents* contents,
                   std::map<std::string, std::string> extra_data)
      : content::WebContentsUserData<RestoredPinState>(*contents),
        extra_data_(std::move(extra_data)) {}

  const std::map<std::string, std::string> extra_data_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(RestoredPinState);

}  // namespace

DEFINE_USER_DATA(RipplePinsTabController);

RipplePinsTabController::RipplePinsTabController(tabs::TabInterface& tab)
    : tab_(tab),
      scoped_unowned_user_data_(tab.GetUnownedUserDataHost(), *this) {
  content::WebContents* const contents = tab.GetContents();
  if (const RestoredPinState* state =
          RestoredPinState::FromWebContents(contents)) {
    pin_id_ = FindValue(state->extra_data(), kPinIdKey);
    pinned_url_ = GURL(FindValue(state->extra_data(), kPinnedUrlKey));
    return_on_activation_ =
        FindValue(state->extra_data(), kReturnKey) == "true";
    contents->RemoveUserData(RestoredPinState::UserDataKey());
  }

  tab_subscriptions_.push_back(tab.RegisterDidActivate(base::BindRepeating(
      &RipplePinsTabController::OnDidActivate, base::Unretained(this))));
  tab_subscriptions_.push_back(tab.RegisterDidInsert(base::BindRepeating(
      &RipplePinsTabController::OnDidInsert, base::Unretained(this))));
  tab_subscriptions_.push_back(tab.RegisterPinnedStateChanged(
      base::BindRepeating(&RipplePinsTabController::OnPinnedStateChanged,
                          base::Unretained(this))));
}

RipplePinsTabController::~RipplePinsTabController() = default;

// static
RipplePinsTabController* RipplePinsTabController::From(
    tabs::TabInterface* tab) {
  return tab ? Get(tab->GetUnownedUserDataHost()) : nullptr;
}

// static
void RipplePinsTabController::StashRestoredState(
    content::WebContents* contents,
    const std::map<std::string, std::string>& extra_data) {
  if (!FindValue(extra_data, kPinIdKey).empty()) {
    RestoredPinState::CreateForWebContents(contents, extra_data);
  }
}

// static
std::map<std::string, std::string> RipplePinsTabController::GetSessionExtraData(
    content::WebContents* contents) {
  RipplePinsTabController* const controller =
      From(tabs::TabInterface::MaybeGetFromContents(contents));
  if (!controller || !controller->IsLinkedPin()) {
    return {};
  }

  return controller->GetExtraData();
}

bool RipplePinsTabController::IsLinkedPin() const {
  return !pin_id_.empty() && tab_->IsPinned();
}

void RipplePinsTabController::SetPin(const std::string& id, const GURL& url) {
  pin_id_ = id;
  pinned_url_ = url;
  PersistSessionData();
}

void RipplePinsTabController::SetPinnedUrl(const GURL& url) {
  pinned_url_ = url;
  PersistSessionData();
}

void RipplePinsTabController::SetReturnOnActivation(bool return_on_activation) {
  if (return_on_activation_ == return_on_activation) {
    return;
  }

  return_on_activation_ = return_on_activation;
  PersistSessionData();
}

void RipplePinsTabController::ClearPin() {
  return_on_activation_ = false;
  if (pin_id_.empty() && pinned_url_.is_empty()) {
    return;
  }

  pin_id_.clear();
  pinned_url_ = GURL();
  PersistSessionData();
}

void RipplePinsTabController::OnDidActivate(tabs::TabInterface* tab) {
  if (!return_on_activation_) {
    return;
  }

  content::NavigationController& controller =
      tab->GetContents()->GetController();
  if (controller.NeedsReload()) {
    ReturnToPinnedUrl();
  } else if (controller.GetPendingEntryIndex() == -1) {
    // The tab was never hibernated, so it keeps its page.
    SetReturnOnActivation(false);
  }

  // Otherwise RipplePinsNavigationThrottle replaces the pending reload.
}

void RipplePinsTabController::ReturnToPinnedUrl() {
  SetReturnOnActivation(false);

  content::WebContents* const contents = tab_->GetContents();
  if (!IsPersistentPin(&tab()) || !pinned_url_.is_valid() ||
      (GetPinnableUrl(contents) == pinned_url_ &&
       !contents->GetController().GetLastCommittedEntry()->GetHasPostData())) {
    return;
  }

  // This also cancels a pending reload of the last page.
  contents->GetController().LoadURL(pinned_url_, content::Referrer(),
                                    ui::PAGE_TRANSITION_AUTO_BOOKMARK,
                                    std::string());
}

void RipplePinsTabController::FollowFirstCommit() {
  Observe(tab_->GetContents());
}

void RipplePinsTabController::DidFinishNavigation(
    content::NavigationHandle* handle) {
  if (!handle->IsInPrimaryMainFrame() || !handle->HasCommitted() ||
      handle->IsSameDocument()) {
    return;
  }

  Observe(nullptr);
  if (!IsLinkedPin()) {
    return;
  }

  content::WebContents* const contents = handle->GetWebContents();
  RipplePinsService* const service = PinnedTabServiceFactory::GetForProfile(
      Profile::FromBrowserContext(contents->GetBrowserContext()));
  if (service) {
    service->SetPinnedUrl(pin_id_, GetPinnableUrl(contents));
  }
}

void RipplePinsTabController::OnDidInsert(tabs::TabInterface* tab) {
  // The tab may have moved to a different window. Drags can insert a pin
  // without pinning it first, so where a pin ends up is only decided once the
  // drag is done.
  if (tab->IsPinned()) {
    PersistSessionData();
  }
}

void RipplePinsTabController::OnPinnedStateChanged(tabs::TabInterface* tab,
                                                   bool pinned) {
  // Session data is only kept for pinned tabs, so a tab that's pinned again,
  // e.g. during a drag, writes it again.
  if (pinned) {
    PersistSessionData();
  } else if (!ArePersistentPinsEnabled(Profile::FromBrowserContext(
                 tab->GetContents()->GetBrowserContext()))) {
    // With sharing on, the service unlinks unpinned tabs once drags are done.
    ClearPin();
  }
}

std::map<std::string, std::string> RipplePinsTabController::GetExtraData()
    const {
  return {
      {kPinIdKey, pin_id_},
      {kPinnedUrlKey, pinned_url_.is_valid() ? pinned_url_.spec() : ""},
      {kReturnKey, base::ToString(return_on_activation_)},
  };
}

void RipplePinsTabController::PersistSessionData() {
  content::WebContents* const contents = tab_->GetContents();
  SessionService* const session_service = SessionServiceFactory::GetForProfile(
      Profile::FromBrowserContext(contents->GetBrowserContext()));
  if (!session_service) {
    return;
  }

  const SessionID window_id =
      sessions::SessionTabHelper::IdForWindowContainingTab(contents);
  const SessionID tab_id = sessions::SessionTabHelper::IdForTab(contents);
  if (!window_id.is_valid() || !tab_id.is_valid()) {
    return;
  }

  for (const auto& [key, value] : GetExtraData()) {
    session_service->AddTabExtraData(window_id, tab_id, key.c_str(), value);
  }
}

}  // namespace ripple_pins
