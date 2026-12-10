// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_RIPPLE_LOCAL_BRIDGE_H_
#define CHROME_BROWSER_RIPPLE_RIPPLE_LOCAL_BRIDGE_H_

#include <memory>
#include <string>

#include "base/files/file_path.h"
#include "base/functional/callback.h"

namespace ripple {

struct BridgeConfig {
  base::FilePath socket_path;  // Defaults to ~/.ripple/bridge.sock
  base::FilePath token_path;   // Defaults to ~/.ripple/bridge.token (0600)
};

// Authenticated local Unix domain socket bridge exposing DevToolsAgentHost
// and Helium Container management without --remote-debugging-port or infobars.
class RippleLocalBridge {
 public:
  using CommandHandler = base::RepeatingCallback<std::string(
      const std::string& method,
      const std::string& params_json)>;

  explicit RippleLocalBridge(BridgeConfig config = DefaultConfig());
  ~RippleLocalBridge();

  RippleLocalBridge(const RippleLocalBridge&) = delete;
  RippleLocalBridge& operator=(const RippleLocalBridge&) = delete;

  static BridgeConfig DefaultConfig();

  // Generates a per-launch random bearer token (0600) and binds the Unix
  // domain socket. Returns false if socket or token creation fails.
  bool Start(CommandHandler handler);
  void Stop();

  bool IsRunning() const { return running_; }
  const std::string& bearer_token() const { return bearer_token_; }
  const BridgeConfig& config() const { return config_; }

  // Constant-time bearer token verification for incoming socket frames.
  bool VerifyToken(const std::string& candidate) const;

 private:
  bool WriteTokenFile();
  std::string GenerateRandomToken() const;

  BridgeConfig config_;
  std::string bearer_token_;
  CommandHandler handler_;
  bool running_ = false;
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_RIPPLE_LOCAL_BRIDGE_H_
