// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACE_CONTROLLER_H_
#define CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACE_CONTROLLER_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "chrome/browser/ripple/sidebar/ripple_spaces_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/sessions/core/session_id.h"
#include "components/tabs/public/tab_interface.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;
class PrefService;
class TabStripModel;

namespace ripple {

// One Space as the UI shows it.
struct Space {
  std::string id;  // Container id; kHomeSpaceId for Home.
  std::u16string name;
  // The Space's tint; nullopt for Home, which follows the browser theme.
  std::optional<SkColor> color;
  // Icon key (ripple_space_icons.h).
  std::string icon;
};

// Drives Ripple Spaces for one window: which Space is active, switching,
// creating and clearing Spaces, and the per-window tint.
//
// The rule that keeps everything consistent: the active tab always belongs to
// the active Space. Activating a tab of another Space (Ctrl+Tab, a link that
// opened in a container, session restore) switches the window to that Space;
// switching Spaces activates that Space's last active tab, or opens a new tab
// in it.
class RippleSpaceController : public TabStripModelObserver {
 public:
  DECLARE_USER_DATA(RippleSpaceController);

  class Observer : public base::CheckedObserver {
   public:
    // The list of Spaces, a name or a color changed.
    virtual void OnSpacesChanged() {}
    // The window switched Space.
    virtual void OnActiveSpaceChanged() {}
    // Tabs were added, removed or activated (for the Clear button).
    virtual void OnSpaceTabsChanged() {}
    // Request to open the inline Space creator/editor in the sidebar.
    virtual void OnSpaceEditorRequested(std::optional<Space> edit_space) {}
  };

  explicit RippleSpaceController(BrowserWindowInterface* browser);
  RippleSpaceController(const RippleSpaceController&) = delete;
  RippleSpaceController& operator=(const RippleSpaceController&) = delete;
  ~RippleSpaceController() override;

  static RippleSpaceController* From(BrowserWindowInterface* browser);

  base::WeakPtr<RippleSpaceController> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }

  // Re-applies the active Space's tint once the window's widget exists.
  void ApplyTint();

  void AddObserver(Observer* observer);
  void RemoveObserver(Observer* observer);

  std::vector<Space> GetSpaces() const;
  Space GetActiveSpace() const;
  std::optional<Space> GetRelativeSpace(int delta) const;
  bool IsOnLastSpace() const;
  const std::string& active_space_id() const;

  // Requests opening the inline Space creation/editing flow in the sidebar.
  void RequestSpaceEditor(std::optional<Space> edit_space = std::nullopt);

  // Shows |id| in this window.
  void SwitchTo(const std::string& id);
  // Switches to the previous/next Space (two-finger swipe, shortcuts).
  void SwitchRelative(int delta);
  // Creates a Space with its own container, named and iconed by the user,
  // and switches to it.
  void CreateSpace(const std::u16string& name,
                   const std::string& icon,
                   std::optional<SkColor> color);
  // Closes the Space's tabs and deletes the Space and its container (its
  // cookies and site data go with it). Not Home.
  void DeleteSpace(const std::string& id);
  // Renames a Space or changes its icon (not Home).
  void RenameSpace(const std::string& id, const std::u16string& name);
  void SetSpaceIcon(const std::string& id, const std::string& icon);
  void SetSpaceColor(const std::string& id, std::optional<SkColor> color);
  // Closes the active Space's unpinned tabs except active, multiselected,
  // folder, audible, Picture-in-Picture, and WebRTC/captured tabs, like Zen's
  // "Clear". Returns the number of tabs closed (recorded for Undo).
  int ClearActiveSpace();
  void UndoClearActiveSpace(int count);
  bool CanClearActiveSpace() const;

  // TabStripModelObserver:
  void OnTabStripModelChanged(TabStripModel* tab_strip_model,
                              const TabStripModelChange& change,
                              const TabStripSelectionChange& selection) override;
  void OnTabPinnedStateChanged(tabs::TabInterface* tab, int index) override;

 private:
  std::vector<int> GetClearableTabIndices() const;
  std::string ResolveSpaceId(const std::string& id) const;
  void SetActiveSpace(const std::string& id);
  void OpenNewTabInActiveSpaceIfEmpty();
  bool ActiveSpaceHasUnpinnedTabs() const;
  void NotifySpacesChanged();

  const raw_ptr<BrowserWindowInterface> browser_;
  const raw_ptr<TabStripModel> model_;
  const raw_ptr<PrefService> prefs_;
  RippleSpaceState state_;
  PrefChangeRegistrar pref_change_registrar_;
  // Last active tab per Space, to return to when switching back.
  std::map<std::string, tabs::TabHandle> last_active_tab_;
  // TabRestoreService entry ids produced by the most recent ClearActiveSpace().
  std::vector<SessionID> last_cleared_entry_ids_;
  base::ObserverList<Observer> observers_;
  ui::ScopedUnownedUserData<RippleSpaceController> scoped_data_;
  base::WeakPtrFactory<RippleSpaceController> weak_factory_{this};
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_SIDEBAR_RIPPLE_SPACE_CONTROLLER_H_
