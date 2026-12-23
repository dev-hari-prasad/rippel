// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_spaces_model.h"
#include "chrome/browser/ripple/sidebar/ripple_folders_model.h"

#include <variant>

#include "brave/components/containers/content/browser/storage_partition_utils.h"
#include "brave/components/containers/core/common/features.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/tabs/public/tab_collection.h"
#include "components/tabs/public/tab_interface.h"

namespace ripple {

void RegisterSpacesProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterListPref(kSpacesListPref);
  registry->RegisterStringPref(kActiveSpacePref, kHomeSpaceId);
  registry->RegisterDictionaryPref(kSpaceIconsPref);
  registry->RegisterIntegerPref(kHomeSpaceColorPref, 0);
  registry->RegisterDoublePref(kThemeTranslucencyPref, 0.0);
  registry->RegisterDoublePref(kThemeIntensityPref, 0.75);
  registry->RegisterDoublePref(kThemeNoisePref, 0.10);
  registry->RegisterStringPref(kThemePatternPref, "noise");
  registry->RegisterListPref(kFoldersPref);
  registry->RegisterBooleanPref(kFavoritesOnboardingDismissedPref, false);
}

DEFINE_USER_DATA(RippleSpaceState);

RippleSpaceState::RippleSpaceState(BrowserWindowInterface* browser)
    : scoped_data_(browser->GetUnownedUserDataHost(), *this) {}

RippleSpaceState::~RippleSpaceState() = default;

// static
RippleSpaceState* RippleSpaceState::From(BrowserWindowInterface* browser) {
  return browser ? Get(browser->GetUnownedUserDataHost()) : nullptr;
}

std::optional<std::string> GetActiveSpaceContainerId(
    BrowserWindowInterface* browser) {
  const RippleSpaceState* state = RippleSpaceState::From(browser);
  if (!state || state->active_space_id().empty()) {
    return std::nullopt;
  }
  return state->active_space_id();
}

std::string GetSpaceIdForTab(const tabs::TabInterface* tab) {
  if (!tab || !tab->GetContents() ||
      !base::FeatureList::IsEnabled(containers::features::kContainers)) {
    return kHomeSpaceId;
  }
  return containers::GetContainerIdForWebContents(tab->GetContents());
}

namespace {

bool IsTabInActiveSpace(const tabs::TabInterface* tab) {
  if (!tab) {
    return true;
  }
  auto* browser =
      const_cast<BrowserWindowInterface*>(tab->GetBrowserWindowInterface());
  const RippleSpaceState* state = RippleSpaceState::From(browser);
  if (!state) {
    return true;
  }
  return GetSpaceIdForTab(tab) == state->active_space_id();
}

}  // namespace

bool IsInActiveSpace(tabs::ConstChildPtr node) {
  if (const auto* tab =
          std::get_if<tabs::ConstDanglingUntriagedTabInterface>(&node)) {
    return IsTabInActiveSpace(tab->get());
  }
  const tabs::TabCollection* collection =
      std::get<tabs::ConstDanglingUntriagedTabCollection>(node).get();
  if (!collection) {
    return true;
  }
  const std::vector<tabs::TabInterface*> tabs = collection->GetTabsRecursive();
  if (tabs.empty()) {
    return true;
  }
  for (const tabs::TabInterface* tab : tabs) {
    if (IsTabInActiveSpace(tab)) {
      return true;
    }
  }
  return false;
}

}  // namespace ripple
