// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/ripple/ripple_layout_state_controller.h"

#include <utility>

#include "base/functional/bind.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"

DEFINE_USER_DATA(RippleLayoutStateController);

RippleLayoutStateController::RippleLayoutStateController(
    BrowserWindowInterface* browser_window,
    PrefService* pref_service)
    : pref_service_(pref_service),
      scoped_unowned_user_data_(browser_window->GetUnownedUserDataHost(),
                                *this) {
  pref_change_registrar_.Init(pref_service_);

  pref_change_registrar_.AddMultiple(
      {prefs::kRippleLayout, prefs::kRippleZenMode},
      base::BindRepeating(&RippleLayoutStateController::NotifyStateChanged,
                          base::Unretained(this)));
}

RippleLayoutStateController::~RippleLayoutStateController() = default;

// static
RippleLayoutStateController* RippleLayoutStateController::From(
    BrowserWindowInterface* browser_window) {
  return Get(browser_window->GetUnownedUserDataHost());
}

bool RippleLayoutStateController::IsClassicLayout() const {
  return GetBrowserLayout() == RippleLayoutType::kClassic;
}

bool RippleLayoutStateController::IsCompactLayout() const {
  return GetBrowserLayout() == RippleLayoutType::kCompact;
}

bool RippleLayoutStateController::IsVerticalLayout() const {
  return GetBrowserLayout() == RippleLayoutType::kVertical;
}

bool RippleLayoutStateController::IsDynamicLayout() const {
  return GetBrowserLayout() == RippleLayoutType::kDynamic;
}

bool RippleLayoutStateController::IsZenModeEnabled() const {
  return pref_service_->GetBoolean(prefs::kRippleZenMode);
}

void RippleLayoutStateController::SetBrowserLayout(RippleLayoutType layout) {
  pref_service_->SetInteger(prefs::kRippleLayout, std::to_underlying(layout));
}

RippleLayoutType RippleLayoutStateController::GetBrowserLayout() const {
  int layout_value = pref_service_->GetInteger(prefs::kRippleLayout);

  if (layout_value < std::to_underlying(RippleLayoutType::kClassic) ||
      layout_value > std::to_underlying(RippleLayoutType::kMaxValue)) {
    return RippleLayoutType::kClassic;
  }

  return static_cast<RippleLayoutType>(layout_value);
}

base::CallbackListSubscription
RippleLayoutStateController::RegisterOnStateChanged(
    StateChangedCallback callback) {
  return on_state_changed_callback_list_.Add(std::move(callback));
}

void RippleLayoutStateController::NotifyStateChanged() {
  on_state_changed_callback_list_.Notify(this);
}
