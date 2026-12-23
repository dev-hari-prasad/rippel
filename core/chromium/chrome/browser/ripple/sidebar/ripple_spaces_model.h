// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACES_MODEL_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACES_MODEL_H_

#include <optional>
#include <string>

#include "components/tabs/public/tab_collection_types.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace user_prefs {
class PrefRegistrySyncable;
}  // namespace user_prefs

// The low-level half of Ripple Spaces, kept free of views and tab strip
// dependencies so that the navigator and the tab strip views can use it.
//
// A Space is an Arc-style browsing identity: every Space except Home is a
// Ripple (Brave) container, i.e. its own StoragePartition with separate
// cookies, storage, logins and service workers, inside the same Profile and
// the same window. A tab's Space is therefore simply the container its
// WebContents lives in; Home is the default partition. Switching Spaces only
// changes which tabs the sidebar shows, so it is instant.
namespace ripple {

// Ordered list of container ids that are Spaces (Home is implicit and first).
inline constexpr char kSpacesListPref[] = "ripple.spaces.list";
// The Space new windows open in.
inline constexpr char kActiveSpacePref[] = "ripple.spaces.active";
// Dictionary: container id -> icon key (see ripple_space_icons.h).
inline constexpr char kSpaceIconsPref[] = "ripple.spaces.icons";
// Optional ARGB tint for Home Space (0 = follow browser theme).
inline constexpr char kHomeSpaceColorPref[] = "ripple.spaces.home_color";
// Window translucency factor for native macOS frame materials (0.0..1.0).
inline constexpr char kThemeTranslucencyPref[] = "ripple.theme.translucency";
// Theme color saturation/intensity factor (0.0..1.0).
inline constexpr char kThemeIntensityPref[] = "ripple.theme.intensity";
// Sidebar grain/noise intensity factor (0.0..1.0).
inline constexpr char kThemeNoisePref[] = "ripple.theme.noise";
// Sidebar overlay pattern ("noise", "dots", "stripes", "grid").
inline constexpr char kThemePatternPref[] = "ripple.theme.pattern";
// Whether the user dismissed the "Drag to add Favorites" empty-state card.
inline constexpr char kFavoritesOnboardingDismissedPref[] =
    "ripple.favorites.onboarding_dismissed";

// The id of the Home Space: the default storage partition.
inline constexpr char kHomeSpaceId[] = "";

void RegisterSpacesProfilePrefs(user_prefs::PrefRegistrySyncable* registry);

// Per-window active Space, owned by the window's RippleSpaceController and
// published as unowned user data on the window.
class RippleSpaceState {
 public:
  DECLARE_USER_DATA(RippleSpaceState);

  explicit RippleSpaceState(BrowserWindowInterface* browser);
  RippleSpaceState(const RippleSpaceState&) = delete;
  RippleSpaceState& operator=(const RippleSpaceState&) = delete;
  ~RippleSpaceState();

  static RippleSpaceState* From(BrowserWindowInterface* browser);

  const std::string& active_space_id() const { return active_space_id_; }
  void set_active_space_id(std::string id) { active_space_id_ = std::move(id); }

 private:
  std::string active_space_id_;
  ui::ScopedUnownedUserData<RippleSpaceState> scoped_data_;
};

// The container id a new tab in |browser| should open in, or nullopt when
// Spaces are off for that window or its active Space is Home.
std::optional<std::string> GetActiveSpaceContainerId(
    BrowserWindowInterface* browser);

// The Space a tab belongs to: its container id, or kHomeSpaceId.
std::string GetSpaceIdForTab(const tabs::TabInterface* tab);

// Whether the sidebar should show a tab-strip node (a tab, or a group/split
// that contains tabs) for the active Space of the node's window. Always true
// when Spaces are off for that window.
bool IsInActiveSpace(tabs::ConstChildPtr node);

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACES_MODEL_H_
