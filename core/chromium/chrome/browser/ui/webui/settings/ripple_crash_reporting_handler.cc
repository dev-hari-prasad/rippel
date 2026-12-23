// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/webui/settings/ripple_crash_reporting_handler.h"

#include "base/functional/bind.h"
#include "base/values.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/crash_upload_list/ripple_crash_reporting.h"
#include "chrome/common/pref_names.h"
#include "components/metrics/metrics_pref_names.h"
#include "content/public/browser/web_ui.h"

namespace settings {

RippleCrashReportingHandler::RippleCrashReportingHandler() = default;
RippleCrashReportingHandler::~RippleCrashReportingHandler() = default;

void RippleCrashReportingHandler::RegisterMessages() {
  web_ui()->RegisterMessageCallback(
      "getRippleCrashReporting",
      base::BindRepeating(&RippleCrashReportingHandler::HandleGetState,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "setRippleCrashReportingMode",
      base::BindRepeating(&RippleCrashReportingHandler::HandleSetMode,
                          base::Unretained(this)));
}

void RippleCrashReportingHandler::OnJavascriptAllowed() {
  pref_member_ = std::make_unique<IntegerPrefMember>();
  pref_member_->Init(
      prefs::kRippleCrashReportingMode, g_browser_process->local_state(),
      base::BindRepeating(&RippleCrashReportingHandler::OnPrefChanged,
                          base::Unretained(this)));
  policy_pref_member_ = std::make_unique<BooleanPrefMember>();
  policy_pref_member_->Init(
      metrics::prefs::kMetricsReportingEnabled,
      g_browser_process->local_state(),
      base::BindRepeating(&RippleCrashReportingHandler::OnPrefChanged,
                          base::Unretained(this)));
}

void RippleCrashReportingHandler::OnJavascriptDisallowed() {
  policy_pref_member_.reset();
  pref_member_.reset();
}

base::DictValue RippleCrashReportingHandler::CreateState() const {
  CHECK(pref_member_);
  const bool managed = ripple::UploadsDisabledByPolicy();
  const ripple::CrashReportingMode mode =
      managed ? ripple::CrashReportingMode::kDisabled
              : ripple::GetCrashReportingMode();

  return base::DictValue()
      .Set("mode", static_cast<int>(mode))
      .Set("managed", managed);
}

void RippleCrashReportingHandler::HandleGetState(const base::ListValue& args) {
  AllowJavascript();
  CHECK_EQ(args.size(), 1u);
  ResolveJavascriptCallback(args[0], CreateState());
}

void RippleCrashReportingHandler::HandleSetMode(const base::ListValue& args) {
  CHECK_EQ(args.size(), 1u);

  const int mode = args[0].GetInt();
  if (!ripple::IsValidCrashReportingMode(mode)) {
    return;
  }
  ripple::SetCrashReportingMode(
      static_cast<ripple::CrashReportingMode>(mode));
}

void RippleCrashReportingHandler::OnPrefChanged() {
  FireWebUIListener("ripple-crash-reporting-change", CreateState());
}

}  // namespace settings
