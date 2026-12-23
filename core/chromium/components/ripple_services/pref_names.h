// Copyright 2025 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef COMPONENTS_RIPPLE_SERVICES_PREF_NAMES_H_
#define COMPONENTS_RIPPLE_SERVICES_PREF_NAMES_H_

namespace prefs {

inline constexpr char kRippleSchemaVersion[] =
    "ripple.services.schema_version";

inline constexpr char kRippleDisableSchemaAlerts[] =
    "ripple.services.disable_schema_alerts";

inline constexpr char kRipplePrefPrefix[] = "ripple.";

inline constexpr char kRippleServicesEnabled[] =
    "ripple.services.enabled";

inline constexpr char kRippleServicesOrigin[] =
    "ripple.services.origin_override";

inline constexpr char kRippleServicesConsented[] =
    "ripple.services.user_consented";

inline constexpr char kRippleDidOnboarding[] =
    "ripple.completed_onboarding";

inline constexpr char kRippleExtProxyEnabled[] =
    "ripple.services.ext_proxy";

inline constexpr char kRippleBangsEnabled[] =
    "ripple.services.bangs";

inline constexpr char kRippleUpdateFetchingEnabled[] =
    "ripple.services.browser_updates";

inline constexpr char kRippleSpellcheckEnabled[] =
    "ripple.services.spellcheck_files";

inline constexpr char kRippleUBlockAssetsEnabled[] =
    "ripple.services.ublock_assets";

inline constexpr char kRippleWebPushEnabled[] = "ripple.services.web_push";

inline constexpr char kRipplePushServer[] = "ripple.services.push_server";
}  // namespace prefs

#endif  // COMPONENTS_RIPPLE_SERVICES_PREF_NAMES_H_
