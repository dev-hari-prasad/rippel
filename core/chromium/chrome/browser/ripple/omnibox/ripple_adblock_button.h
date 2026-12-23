// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_OMNIBOX_RIPPLE_ADBLOCK_BUTTON_H_
#define CHROME_BROWSER_RIPPLE_OMNIBOX_RIPPLE_ADBLOCK_BUTTON_H_

#include <string>

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "chrome/browser/extensions/extension_action_dispatcher.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_observer.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/button/image_button.h"

class BrowserWindowInterface;

class Profile;

namespace views {
class FlexLayoutView;
class View;
}  // namespace views

namespace extensions {
class Extension;
class ExtensionAction;
}  // namespace extensions

namespace ripple {

// The content blocker's button at the right end of the address bar, in the
// place Brave puts its Shields button. The blocker is uBlock Origin, shipped
// as a component extension; this button replaces its toolbar action:
//  - a monochrome uBlock mark in the omnibox icon color (follows the theme),
//  - the number of requests blocked on the current page as a small badge,
//  - a click opens uBlock's own popup, anchored to this button.
class RippleAdblockButton : public views::ImageButton,
                            public extensions::ExtensionActionDispatcher::Observer,
                            public extensions::ExtensionRegistryObserver,
                            public TabStripModelObserver {
  METADATA_HEADER(RippleAdblockButton, views::ImageButton)

 public:
  explicit RippleAdblockButton(BrowserWindowInterface* browser);
  RippleAdblockButton(const RippleAdblockButton&) = delete;
  RippleAdblockButton& operator=(const RippleAdblockButton&) = delete;
  ~RippleAdblockButton() override;

  // extensions::ExtensionActionDispatcher::Observer:
  void OnExtensionActionUpdated(
      extensions::ExtensionAction* extension_action,
      content::WebContents* web_contents,
      content::BrowserContext* browser_context) override;
  void OnShuttingDown() override;

  // extensions::ExtensionRegistryObserver:
  void OnExtensionLoaded(content::BrowserContext* browser_context,
                         const extensions::Extension* extension) override;
  void OnExtensionUnloaded(content::BrowserContext* browser_context,
                           const extensions::Extension* extension,
                           extensions::UnloadedExtensionReason reason) override;

  // TabStripModelObserver:
  void OnTabStripModelChanged(TabStripModel* tab_strip_model,
                              const TabStripModelChange& change,
                              const TabStripSelectionChange& selection) override;

  // views::ImageButton:
  void PaintButtonContents(gfx::Canvas* canvas) override;
  void OnThemeChanged() override;

 private:
  void OnPressed();
  const extensions::Extension* GetExtension() const;
  extensions::ExtensionAction* GetAction() const;
  int GetActiveTabId() const;
  // Updates visibility, badge and tooltip for the active tab.
  void UpdateState();

  const raw_ptr<BrowserWindowInterface> browser_;
  const raw_ptr<Profile> profile_;
  std::string badge_text_;

  base::ScopedObservation<extensions::ExtensionActionDispatcher,
                          extensions::ExtensionActionDispatcher::Observer>
      dispatcher_observation_{this};
  base::ScopedObservation<extensions::ExtensionRegistry,
                          extensions::ExtensionRegistryObserver>
      registry_observation_{this};
};

// Hook for LocationBarView: creates the button when the feature is on and the
// window has tabs. Returns nullptr otherwise.
views::View* MaybeAddAdblockButton(views::View* location_bar,
                                   BrowserWindowInterface* browser);

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_OMNIBOX_RIPPLE_ADBLOCK_BUTTON_H_
