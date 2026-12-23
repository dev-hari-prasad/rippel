// Copyright 2025 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef COMPONENTS_RIPPLE_SERVICES_RIPPLE_SERVICES_HELPERS_H_
#define COMPONENTS_RIPPLE_SERVICES_RIPPLE_SERVICES_HELPERS_H_

#include "base/functional/bind.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "url/gurl.h"

namespace ripple {

const char kRippleDefaultOrigin[] =
    "https://services.helium.imput.net";

const char kRippleDummyOrigin[] =
    "https://helium-services-are-disabled.qjz9zk";

const char kRippleDefaultPushServer[] = "wss://push.helium.computer/";

bool ShouldAccessServices(const PrefService& prefs);

COMPONENT_EXPORT(RIPPLE) bool ShouldFetchBangs(const PrefService& prefs);
COMPONENT_EXPORT(RIPPLE) bool ShouldAccessExtensionService(const PrefService& prefs);
COMPONENT_EXPORT(RIPPLE) bool ShouldAccessUpdateService(const PrefService& prefs);
COMPONENT_EXPORT(RIPPLE) bool ShouldAccessComponentUpdateService(const PrefService& prefs);
COMPONENT_EXPORT(RIPPLE) bool ShouldAccessUBlockAssets(const PrefService& prefs);
COMPONENT_EXPORT(RIPPLE) bool ShouldAccessPushService(const PrefService& prefs);
COMPONENT_EXPORT(RIPPLE) GURL GetServicesBaseURL(const PrefService& prefs);
COMPONENT_EXPORT(RIPPLE) GURL GetDummyURL();
COMPONENT_EXPORT(RIPPLE) GURL GetExtensionUpdateURL(const PrefService& prefs);
COMPONENT_EXPORT(RIPPLE) GURL GetWebstoreSnippetURL(const PrefService& prefs, std::string_view id);
COMPONENT_EXPORT(RIPPLE) GURL GetSpellcheckURL(const PrefService& prefs);
COMPONENT_EXPORT(RIPPLE) GURL GetBrowserUpdateURL(const PrefService& prefs);
COMPONENT_EXPORT(RIPPLE) bool IsRippleComponentServerURL(const GURL& url);
COMPONENT_EXPORT(RIPPLE) GURL GetComponentUpdateURL(const PrefService* prefs);
COMPONENT_EXPORT(RIPPLE) GURL GetUBlockAssetsURL(const PrefService& prefs);
COMPONENT_EXPORT(RIPPLE) GURL GetPushServiceURL(const PrefService& prefs);
COMPONENT_EXPORT(RIPPLE) std::optional<GURL> GetValidUserOverridenURL(std::string_view user_url_);
COMPONENT_EXPORT(RIPPLE) void ConfigurePrefChangeRegistrarFor(std::string_view pref_name,
                            PrefChangeRegistrar& registrar, const base::RepeatingClosure& observer);
}  // namespace ripple

#endif  // COMPONENTS_RIPPLE_SERVICES_RIPPLE_SERVICES_HELPERS_H_
