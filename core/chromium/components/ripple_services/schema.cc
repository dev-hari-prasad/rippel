// Copyright 2025 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "components/ripple_services/schema.h"

#include "components/ripple_services/ripple_services_helpers.h"
#include "components/ripple_services/pref_names.h"
#include "components/prefs/pref_service.h"

namespace ripple {

bool HasAcceptedSchema(const PrefService& prefs, int version) {
  return prefs.GetBoolean(prefs::kRippleDisableSchemaAlerts) ||
         prefs.GetInteger(prefs::kRippleSchemaVersion) >= version;
}

void AcceptCurrentSchema(PrefService& prefs) {
  prefs.SetInteger(prefs::kRippleSchemaVersion, kRippleCurrentSchemaVersion);
}

bool ShouldShowSchemaNotification(const PrefService& prefs) {
  return ShouldAccessServices(prefs) &&
         !HasAcceptedSchema(prefs, kRippleCurrentSchemaVersion);
}

ServicesChangelog& GetChangelog() {
  static constexpr auto kRippleSchemaChangelog =
      base::MakeFixedFlatMap<int, std::string_view>({
          {
            1,
            "Automatic component updates are now available. They're managed by the same toggle that enables automatic browser updates.\n"
            "From now on, you'll be notified about major changes to Ripple services. Even though these notifications are extremely rare, you can choose to ignore them and accept all future changes automatically."
          }
          // TODO: before enabling kRippleWebPush by default, add this entry,
          // bump kRippleCurrentSchemaVersion to 2 and require
          // HasAcceptedSchema(prefs, 2) in ShouldAccessPushService().
          // {
          //   2,
          //   "Push notifications are now available. When a website you've "
          //   "allowed to send notifications subscribes to them, Ripple "
          //   "keeps a connection to the Ripple push server to receive them."
          // }
      });

  return kRippleSchemaChangelog;
}

}  // namespace ripple
