// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_RIPPLE_PASSWORD_PROTECTION_BRIDGE_H_
#define CHROME_BROWSER_RIPPLE_RIPPLE_PASSWORD_PROTECTION_BRIDGE_H_

#include <string>
#include <vector>

namespace content {
class WebContents;
}

namespace ripple {

enum class AgentAccessPolicy {
  kAlwaysAllow,
  kAskEveryTime,
  kNever,
};

struct CredentialMetadata {
  std::string id;
  std::string signon_realm;
  std::string username_value;
  AgentAccessPolicy policy = AgentAccessPolicy::kAskEveryTime;
};

// Blink Protection Layer over Chromium's native password_manager::PasswordStoreInterface.
// Blink stores zero passwords itself: credentials stay in Chromium's LoginDatabase /
// macOS Keychain (OSRipplept), while Blink enforces origin checks, Incognito blocks,
// Touch ID prompts, and blind WebContents injection.
class RipplePasswordProtectionBridge {
 public:
  static bool IsVaultAllowedForContents(const content::WebContents* contents);

  static bool VerifyExactOriginMatch(const content::WebContents* contents,
                                     const std::string& expected_origin);
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_RIPPLE_PASSWORD_PROTECTION_BRIDGE_H_
