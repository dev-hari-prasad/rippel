// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_ONBOARDING_RIPPLE_ONBOARDING_SYSTEM_H_
#define CHROME_BROWSER_RIPPLE_ONBOARDING_RIPPLE_ONBOARDING_SYSTEM_H_

#include <string>
#include <vector>

#include "base/functional/callback_forward.h"
#include "base/values.h"
#include "ui/gfx/native_ui_types.h"

namespace gfx {
class Rect;
}

namespace ripple {

// OS-level switches from the last onboarding question. All of them do their
// work off the UI thread and are no-ops on platforms without the concept.

// Keeps Ripple in the macOS Dock (the same helper Chrome's pin infobar uses).
void AddRippleToDock();

// Registers or unregisters Ripple as a login item (SMAppService, macOS 13+).
void SetRippleLaunchAtLogin(bool enabled);

// Looks for the coding-agent CLIs Ripple can drive and replies with
// {codex: bool, opencode: bool, antigravity: bool}.
void DetectAgentClis(base::OnceCallback<void(base::DictValue)> callback);

// Looks up each app by its display name (e.g. "Google Chrome", "Arc") in the
// usual Applications folders and replies with {name: "data:image/png;..."}
// holding the icon macOS shows for it, `px` pixels square. Names it can't
// find are left out, so the page falls back to its own artwork.
void GetAppIcons(std::vector<std::string> names,
                 int px,
                 base::OnceCallback<void(base::DictValue)> callback);

// Returns the display name of the OS default HTTPS browser (e.g. "Google Chrome",
// "Arc", "Safari") using LaunchServices without touching any browser's data
// directory (so no macOS TCC prompts are triggered). Empty if unknown.
std::string GetSystemDefaultBrowserName();

// The last beat of onboarding: the popup window grows out to `target`
// (screen coordinates, normally the browser window) while fading away, so
// the page's dive animation reads as zooming into the browser. Runs `done`
// when finished, or straight away where there is no native animation.
void AnimateOnboardingWindowOut(gfx::NativeWindow window,
                                const gfx::Rect& target,
                                base::OnceClosure done);

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_ONBOARDING_RIPPLE_ONBOARDING_SYSTEM_H_
