// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/sidebar/ripple_space_controller.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/uuid.h"
#include "base/values.h"
#include "brave/components/containers/core/browser/prefs.h"
#include "brave/components/containers/core/browser/pref_names.h"
#include "brave/components/containers/core/mojom/containers.mojom.h"
#include "chrome/browser/ripple/sidebar/ripple_folders_model.h"
#include "chrome/browser/ripple/sidebar/ripple_pinned_tab_state.h"
#include "chrome/browser/ripple/sidebar/ripple_space_icons.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/tab_restore_service_factory.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_live_tab_context.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/sessions/core/tab_restore_service.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/base_window.h"
#include "ui/base/mojom/window_open_disposition.mojom-shared.h"
#include "ui/views/widget/widget.h"

namespace ripple {

namespace {

// Space tints, picked in turn for new Spaces. Arc-like soft hues that keep
// dark text legible in light mode; the color pipeline derives the dark-mode
// tonal palette from them.

std::vector<std::string> GetSpaceIds(const PrefService& prefs) {
  std::vector<std::string> ids;
  for (const base::Value& value : prefs.GetList(kSpacesListPref)) {
    if (value.is_string() && !value.GetString().empty()) {
      ids.push_back(value.GetString());
    }
  }
  return ids;
}

}  // namespace

DEFINE_USER_DATA(RippleSpaceController);

RippleSpaceController::RippleSpaceController(BrowserWindowInterface* browser)
    : browser_(browser),
      model_(browser->GetTabStripModel()),
      prefs_(browser->GetProfile()->GetPrefs()),
      state_(browser),
      scoped_data_(browser->GetUnownedUserDataHost(), *this) {
  // New windows open in the Space used last, like Arc.
  const std::string last = prefs_->GetString(kActiveSpacePref);
  const std::vector<std::string> ids = GetSpaceIds(*prefs_);
  state_.set_active_space_id(std::ranges::contains(ids, last) ? last
                                                              : kHomeSpaceId);
  // A restored window may come back with a tab of another Space active.
  if (tabs::TabInterface* active = model_->GetActiveTab()) {
    if (!model_->IsTabPinned(model_->active_index())) {
      state_.set_active_space_id(ResolveSpaceId(GetSpaceIdForTab(active)));
    }
  }

  pref_change_registrar_.Init(prefs_);
  pref_change_registrar_.Add(
      kSpacesListPref,
      base::BindRepeating(&RippleSpaceController::NotifySpacesChanged,
                          base::Unretained(this)));
  pref_change_registrar_.Add(
      kSpaceIconsPref,
      base::BindRepeating(&RippleSpaceController::NotifySpacesChanged,
                          base::Unretained(this)));
  pref_change_registrar_.Add(
      kHomeSpaceColorPref,
      base::BindRepeating(&RippleSpaceController::NotifySpacesChanged,
                          base::Unretained(this)));
  pref_change_registrar_.Add(
      containers::prefs::kContainersList,
      base::BindRepeating(&RippleSpaceController::NotifySpacesChanged,
                          base::Unretained(this)));

  // Seed initial pinned URLs for tabs restored in pinned state.
  for (int i = 0; i < model_->IndexOfFirstNonPinnedTab(); ++i) {
    if (tabs::TabInterface* tab = model_->GetTabAtIndex(i)) {
      if (content::WebContents* wc = tab->GetContents();
          wc && !GetPinnedTabUrl(wc).is_valid()) {
        SetPinnedTabUrl(wc, wc->GetVisibleURL());
      }
    }
  }

  model_->AddObserver(this);
  // The widget may not exist yet; the tint is applied again on switches and
  // by the sidebar once it is attached.
  ApplyTint();
}

RippleSpaceController::~RippleSpaceController() {
  model_->RemoveObserver(this);
}

// static
RippleSpaceController* RippleSpaceController::From(
    BrowserWindowInterface* browser) {
  return browser ? Get(browser->GetUnownedUserDataHost()) : nullptr;
}

void RippleSpaceController::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void RippleSpaceController::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

std::vector<Space> RippleSpaceController::GetSpaces() const {
  std::vector<Space> spaces;
  const uint32_t home_raw =
      static_cast<uint32_t>(prefs_->GetInteger(kHomeSpaceColorPref));
  std::optional<SkColor> home_color =
      home_raw != 0 ? std::optional<SkColor>(home_raw) : std::nullopt;
  spaces.push_back({kHomeSpaceId, u"Home", home_color, "home"});
  const base::DictValue& icons = prefs_->GetDict(kSpaceIconsPref);
  for (const std::string& id : GetSpaceIds(*prefs_)) {
    containers::mojom::ContainerPtr container =
        containers::GetContainerFromPrefs(*prefs_, id);
    if (!container) {
      continue;
    }
    const std::string* icon = icons.FindString(id);
    std::optional<SkColor> color =
        container->background_color != 0
            ? std::optional<SkColor>(container->background_color)
            : std::nullopt;
    spaces.push_back({id, base::UTF8ToUTF16(container->name), color,
                      icon ? *icon : std::string("folder")});
  }
  return spaces;
}

Space RippleSpaceController::GetActiveSpace() const {
  for (Space& space : GetSpaces()) {
    if (space.id == state_.active_space_id()) {
      return std::move(space);
    }
  }
  return {kHomeSpaceId, u"Home", std::nullopt, "home"};
}

std::optional<Space> RippleSpaceController::GetRelativeSpace(int delta) const {
  const std::vector<Space> spaces = GetSpaces();
  const int count = static_cast<int>(spaces.size());
  if (count <= 1 || delta == 0) {
    return std::nullopt;
  }
  const auto it =
      std::ranges::find(spaces, state_.active_space_id(), &Space::id);
  const int current =
      it == spaces.end() ? 0 : static_cast<int>(it - spaces.begin());
  const int next = ((current + delta) % count + count) % count;
  return spaces[next];
}

bool RippleSpaceController::IsOnLastSpace() const {
  const std::vector<Space> spaces = GetSpaces();
  if (spaces.empty()) {
    return true;
  }
  return spaces.back().id == state_.active_space_id();
}

void RippleSpaceController::RequestSpaceEditor(
    std::optional<Space> edit_space) {
  for (Observer& observer : observers_) {
    observer.OnSpaceEditorRequested(edit_space);
  }
}

const std::string& RippleSpaceController::active_space_id() const {
  return state_.active_space_id();
}

void RippleSpaceController::SwitchTo(const std::string& id) {
  const std::string target_id = ResolveSpaceId(id);
  if (target_id == state_.active_space_id()) {
    return;
  }
  SetActiveSpace(target_id);

  // Return to the Space's last active tab if it is still in this window.
  auto it = last_active_tab_.find(target_id);
  if (it != last_active_tab_.end()) {
    if (tabs::TabInterface* tab = it->second.Get()) {
      const int index = model_->GetIndexOfTab(tab);
      if (index != TabStripModel::kNoTab &&
          ResolveSpaceId(GetSpaceIdForTab(tab)) == target_id) {
        model_->ActivateTabAt(index);
        return;
      }
    }
  }
  // Otherwise its most recent unpinned tab, scanning from the end.
  for (int i = model_->count() - 1; i >= model_->IndexOfFirstNonPinnedTab();
       --i) {
    if (ResolveSpaceId(GetSpaceIdForTab(model_->GetTabAtIndex(i))) ==
        target_id) {
      model_->ActivateTabAt(i);
      return;
    }
  }
  // An empty Space shows a fresh tab, opened in its container by the
  // navigator (GetActiveSpaceContainerId).
  chrome::NewTab(browser_.get(), NewTabTypes::kNewTabButton);
}

void RippleSpaceController::SwitchRelative(int delta) {
  const std::vector<Space> spaces = GetSpaces();
  const int count = static_cast<int>(spaces.size());
  if (count <= 1 || delta == 0) {
    return;
  }
  const auto it =
      std::ranges::find(spaces, state_.active_space_id(), &Space::id);
  const int current = it == spaces.end() ? 0 : static_cast<int>(it - spaces.begin());
  // Wrap around smoothly, matching Zen's ZenSpacesSwipe behavior.
  const int next = ((current + delta) % count + count) % count;
  SwitchTo(spaces[next].id);
}

void RippleSpaceController::CreateSpace(const std::u16string& name,
                                        const std::string& icon,
                                        std::optional<SkColor> color) {
  if (name.empty()) {
    return;
  }
  const std::vector<std::string> ids = GetSpaceIds(*prefs_);
  auto container = containers::mojom::Container::New();
  container->id = base::Uuid::GenerateRandomV4().AsLowercaseString();
  container->name = base::UTF16ToUTF8(name);
  container->icon = containers::mojom::Icon::kDefault;
  container->background_color = color.value_or(0);
  const std::string id = container->id;

  std::vector<containers::mojom::ContainerPtr> containers =
      containers::GetContainersFromPrefs(*prefs_);
  containers.push_back(std::move(container));
  containers::SetContainersToPrefs(std::move(containers), *prefs_);
  {
    ScopedDictPrefUpdate update(prefs_, kSpaceIconsPref);
    update->Set(id, icon);
  }
  {
    ScopedListPrefUpdate update(prefs_, kSpacesListPref);
    update->Append(id);
  }
  SwitchTo(id);
}

void RippleSpaceController::DeleteSpace(const std::string& id) {
  if (id == kHomeSpaceId) {
    return;
  }
  // Switch every window of this profile currently viewing |id| back to Home
  // before closing its tabs so OnTabStripModelChanged does not open a fresh
  // tab in the Space being deleted.
  for (BrowserWindowInterface* browser : GetAllBrowserWindowInterfaces()) {
    if (!browser || browser->GetProfile() != browser_->GetProfile()) {
      continue;
    }
    if (RippleSpaceController* controller = RippleSpaceController::From(browser);
        controller && controller->active_space_id() == id) {
      controller->SwitchTo(kHomeSpaceId);
    }
    TabStripModel* window_model = browser->GetTabStripModel();
    if (!window_model) {
      continue;
    }
    // Close non-pinned tabs in this Space from the end so indices stay valid;
    // pinned Favorites are shared across Spaces and are skipped.
    for (int i = window_model->count() - 1;
         i >= window_model->IndexOfFirstNonPinnedTab(); --i) {
      if (GetSpaceIdForTab(window_model->GetTabAtIndex(i)) == id) {
        window_model->CloseWebContentsAt(i, TabCloseTypes::CLOSE_USER_GESTURE);
      }
    }
  }
  {
    ScopedDictPrefUpdate update(prefs_, kSpaceIconsPref);
    update->Remove(id);
  }
  {
    ScopedListPrefUpdate update(prefs_, kSpacesListPref);
    update->EraseValue(base::Value(id));
  }
  // Removing the container lets the containers service delete its storage.
  std::vector<containers::mojom::ContainerPtr> containers =
      containers::GetContainersFromPrefs(*prefs_);
  std::erase_if(containers, [&](const auto& c) { return c->id == id; });
  containers::SetContainersToPrefs(std::move(containers), *prefs_);
}

void RippleSpaceController::RenameSpace(const std::string& id,
                                        const std::u16string& name) {
  if (id == kHomeSpaceId || name.empty()) {
    return;
  }
  std::vector<containers::mojom::ContainerPtr> containers =
      containers::GetContainersFromPrefs(*prefs_);
  for (auto& container : containers) {
    if (container->id == id) {
      container->name = base::UTF16ToUTF8(name);
    }
  }
  containers::SetContainersToPrefs(std::move(containers), *prefs_);
}

void RippleSpaceController::SetSpaceIcon(const std::string& id,
                                         const std::string& icon) {
  if (id == kHomeSpaceId) {
    return;
  }
  ScopedDictPrefUpdate update(prefs_, kSpaceIconsPref);
  update->Set(id, icon);
}

void RippleSpaceController::SetSpaceColor(const std::string& id,
                                          std::optional<SkColor> color) {
  if (id == kHomeSpaceId) {
    prefs_->SetInteger(kHomeSpaceColorPref,
                       static_cast<int>(color.value_or(0)));
    return;
  }
  std::vector<containers::mojom::ContainerPtr> containers =
      containers::GetContainersFromPrefs(*prefs_);
  for (auto& container : containers) {
    if (container->id == id) {
      container->background_color = color.value_or(0);
    }
  }
  containers::SetContainersToPrefs(std::move(containers), *prefs_);
}

int RippleSpaceController::ClearActiveSpace() {
  const std::vector<int> indices = GetClearableTabIndices();
  std::vector<tabs::TabHandle> handles;
  std::vector<content::WebContents*> contents_to_close;
  handles.reserve(indices.size());
  contents_to_close.reserve(indices.size());
  for (int index : indices) {
    if (tabs::TabInterface* tab = model_->GetTabAtIndex(index)) {
      if (content::WebContents* contents = tab->GetContents()) {
        handles.push_back(tab->GetHandle());
        contents_to_close.push_back(contents);
      }
    }
  }
  if (contents_to_close.empty()) {
    last_cleared_entry_ids_.clear();
    return 0;
  }

  sessions::TabRestoreService* restore_service =
      TabRestoreServiceFactory::GetForProfile(browser_->GetProfile());
  std::optional<SessionID> prev_front_id;
  if (restore_service && !restore_service->entries().empty()) {
    prev_front_id = restore_service->entries().front()->id;
  }

  // TabStripModel::CloseTabs is private; close one at a time, resolving each
  // index just before closing since earlier closes shift positions.
  for (content::WebContents* contents : contents_to_close) {
    const int index = model_->GetIndexOfWebContents(contents);
    if (index != TabStripModel::kNoTab) {
      model_->CloseWebContentsAt(
          index, TabCloseTypes::CLOSE_USER_GESTURE |
                     TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
    }
  }

  last_cleared_entry_ids_.clear();
  if (restore_service) {
    for (const auto& entry : restore_service->entries()) {
      if (prev_front_id && entry->id == *prev_front_id) {
        break;
      }
      last_cleared_entry_ids_.push_back(entry->id);
    }
  }

  int closed = 0;
  for (tabs::TabHandle handle : handles) {
    tabs::TabInterface* tab = handle.Get();
    if (!tab || model_->GetIndexOfTab(tab) == TabStripModel::kNoTab) {
      ++closed;
    }
  }
  return closed;
}

void RippleSpaceController::UndoClearActiveSpace(int count) {
  sessions::TabRestoreService* restore_service =
      TabRestoreServiceFactory::GetForProfile(browser_->GetProfile());
  sessions::LiveTabContext* context =
      BrowserLiveTabContext::From(browser_.get());
  if (!restore_service || !context) {
    last_cleared_entry_ids_.clear();
    return;
  }
  std::vector<SessionID> entry_ids = std::move(last_cleared_entry_ids_);
  last_cleared_entry_ids_.clear();
  // entries() is newest-first; restore in reverse so original tab order is
  // preserved.
  for (auto it = entry_ids.rbegin(); it != entry_ids.rend(); ++it) {
    restore_service->RestoreEntryById(
        context, *it, ui::mojom::WindowOpenDisposition::kUnknown);
  }
}

bool RippleSpaceController::CanClearActiveSpace() const {
  return !GetClearableTabIndices().empty();
}

std::vector<int> RippleSpaceController::GetClearableTabIndices() const {
  std::vector<int> indices;
  const int active = model_->active_index();
  for (int i = model_->count() - 1; i >= model_->IndexOfFirstNonPinnedTab();
       --i) {
    if (i == active || model_->IsTabSelected(i)) {
      continue;
    }
    tabs::TabInterface* tab = model_->GetTabAtIndex(i);
    if (!tab ||
        ResolveSpaceId(GetSpaceIdForTab(tab)) != state_.active_space_id()) {
      continue;
    }
    content::WebContents* contents = tab->GetContents();
    if (!contents) {
      continue;
    }
    // Never clear folder tabs, audible tabs, Picture-in-Picture, or active
    // WebRTC/media-capture tabs (matching Zen's #getClosableTabs).
    if (!GetWebContentsFolderItemId(contents).empty() ||
        contents->IsCurrentlyAudible() ||
        contents->HasPictureInPictureVideo() ||
        contents->IsBeingCaptured()) {
      continue;
    }
    indices.push_back(i);
  }
  return indices;
}

void RippleSpaceController::OnTabPinnedStateChanged(tabs::TabInterface* tab,
                                                    int index) {
  if (!tab) {
    return;
  }
  content::WebContents* wc = tab->GetContents();
  if (!wc) {
    return;
  }
  if (tab->IsPinned()) {
    SetPinnedTabUrl(wc, wc->GetVisibleURL());
  } else {
    ClearPinnedTabUrl(wc);
    if (tab->IsActivated()) {
      const std::string id = ResolveSpaceId(GetSpaceIdForTab(tab));
      last_active_tab_[id] = tab->GetHandle();
      if (id != state_.active_space_id()) {
        SetActiveSpace(id);
      }
    }
  }
  for (Observer& observer : observers_) {
    observer.OnSpaceTabsChanged();
  }
}

void RippleSpaceController::OnTabStripModelChanged(
    TabStripModel*,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  // Closing a Space's last tab keeps the user in that Space, like Arc,
  // instead of jumping to whichever Space owns the neighbouring tab: stay,
  // and open a fresh tab in it once the model is done notifying.
  bool removed_from_active_space = false;
  if (change.type() == TabStripModelChange::kRemoved) {
    for (const auto& removed : change.GetRemove()->contents) {
      if (removed.tab && removed.contents && !removed.tab->IsPinned() &&
          ResolveSpaceId(GetSpaceIdForTab(removed.tab)) ==
              state_.active_space_id()) {
        removed_from_active_space = true;
      }
    }
  }
  const bool keep_space = removed_from_active_space && !model_->empty() &&
                          !model_->closing_all() &&
                          !browser_->IsDeleteScheduled() &&
                          !ActiveSpaceHasUnpinnedTabs();
  if (keep_space) {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&RippleSpaceController::OpenNewTabInActiveSpaceIfEmpty,
                       weak_factory_.GetWeakPtr()));
  } else if (selection.active_tab_changed() && selection.new_tab) {
    tabs::TabInterface* tab = selection.new_tab;
    const int index = model_->GetIndexOfTab(tab);
    // Favorites (pinned tabs) are shared by all Spaces, as in Arc.
    if (index != TabStripModel::kNoTab && !model_->IsTabPinned(index)) {
      const std::string id = ResolveSpaceId(GetSpaceIdForTab(tab));
      last_active_tab_[id] = tab->GetHandle();
      if (id != state_.active_space_id()) {
        SetActiveSpace(id);
      }
    }
  }

  for (Observer& observer : observers_) {
    observer.OnSpaceTabsChanged();
  }
}

bool RippleSpaceController::ActiveSpaceHasUnpinnedTabs() const {
  for (int i = model_->IndexOfFirstNonPinnedTab(); i < model_->count(); ++i) {
    if (ResolveSpaceId(GetSpaceIdForTab(model_->GetTabAtIndex(i))) ==
        state_.active_space_id()) {
      return true;
    }
  }
  return false;
}

void RippleSpaceController::OpenNewTabInActiveSpaceIfEmpty() {
  if (model_->empty() || model_->closing_all() ||
      ActiveSpaceHasUnpinnedTabs() || browser_->IsDeleteScheduled()) {
    return;
  }
  chrome::NewTab(browser_.get(), NewTabTypes::kNewTabButton);
}

std::string RippleSpaceController::ResolveSpaceId(
    const std::string& id) const {
  if (id.empty() || id == kHomeSpaceId) {
    return kHomeSpaceId;
  }
  const std::vector<std::string> ids = GetSpaceIds(*prefs_);
  if (!std::ranges::contains(ids, id) ||
      !containers::GetContainerFromPrefs(*prefs_, id)) {
    return kHomeSpaceId;
  }
  return id;
}

void RippleSpaceController::SetActiveSpace(const std::string& id) {
  const std::string resolved_id = ResolveSpaceId(id);
  state_.set_active_space_id(resolved_id);
  prefs_->SetString(kActiveSpacePref, resolved_id);
  // Defer tint application until after the current input event unwinds so any
  // transient bubble/hover-card/menu being dismissed finishes tearing down
  // before Widget::ThemeChanged() notifies observers.
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&RippleSpaceController::ApplyTint,
                     weak_factory_.GetWeakPtr()));
  for (Observer& observer : observers_) {
    observer.OnActiveSpaceChanged();
  }
}

void RippleSpaceController::ApplyTint() {
  ui::BaseWindow* window = browser_->GetWindow();
  if (!window) {
    return;
  }
  views::Widget* widget =
      views::Widget::GetWidgetForNativeWindow(window->GetNativeWindow());
  if (!widget) {
    return;
  }
  // Re-seeds the window's whole tonal palette (frame, sidebar, toolbar, tab
  // fills, omnibox) from the Space color, for this window only. Home follows
  // the profile's theme.
  widget->SetUserColorOverride(GetActiveSpace().color);
}

void RippleSpaceController::NotifySpacesChanged() {
  // A Space whose container was deleted (e.g. from Settings) falls back to
  // Home.
  const std::vector<std::string> ids = GetSpaceIds(*prefs_);
  if (!state_.active_space_id().empty() &&
      (!std::ranges::contains(ids, state_.active_space_id()) ||
       !containers::GetContainerFromPrefs(*prefs_, state_.active_space_id()))) {
    SetActiveSpace(kHomeSpaceId);
  } else {
    ApplyTint();
  }
  for (Observer& observer : observers_) {
    observer.OnSpacesChanged();
  }
}

}  // namespace ripple
