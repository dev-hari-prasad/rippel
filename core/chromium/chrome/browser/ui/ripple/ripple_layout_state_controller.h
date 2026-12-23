// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_RIPPLE_RIPPLE_LAYOUT_STATE_CONTROLLER_H_
#define CHROME_BROWSER_UI_RIPPLE_RIPPLE_LAYOUT_STATE_CONTROLLER_H_

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;
class PrefService;

enum class RippleLayoutType {
  kClassic = 0,
  kCompact = 1,
  kVertical = 2,
  kDynamic = 3,
  kMaxValue = kDynamic,
};

class RippleLayoutStateController {
 public:
  DECLARE_USER_DATA(RippleLayoutStateController);

  explicit RippleLayoutStateController(BrowserWindowInterface* browser_window,
                                       PrefService* pref_service);
  RippleLayoutStateController(const RippleLayoutStateController&) = delete;
  RippleLayoutStateController& operator=(const RippleLayoutStateController&) =
      delete;
  ~RippleLayoutStateController();

  static RippleLayoutStateController* From(
      BrowserWindowInterface* browser_window);

  bool IsClassicLayout() const;
  bool IsCompactLayout() const;
  bool IsVerticalLayout() const;
  bool IsDynamicLayout() const;
  bool IsZenModeEnabled() const;

  void SetBrowserLayout(RippleLayoutType layout);
  RippleLayoutType GetBrowserLayout() const;

  using StateChangedCallback =
      base::RepeatingCallback<void(RippleLayoutStateController*)>;
  base::CallbackListSubscription RegisterOnStateChanged(
      StateChangedCallback callback);

 private:
  void NotifyStateChanged();

  const raw_ptr<PrefService> pref_service_;
  PrefChangeRegistrar pref_change_registrar_;
  base::RepeatingCallbackList<void(RippleLayoutStateController*)>
      on_state_changed_callback_list_;
  ui::ScopedUnownedUserData<RippleLayoutStateController>
      scoped_unowned_user_data_;
};

#endif  // CHROME_BROWSER_UI_RIPPLE_RIPPLE_LAYOUT_STATE_CONTROLLER_H_
