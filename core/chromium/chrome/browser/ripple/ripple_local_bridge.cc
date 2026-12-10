// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/ripple_local_bridge.h"

#include <utility>

#include "base/base64url.h"
#include "base/files/file_util.h"
#include "base/path_service.h"
#include "base/rand_util.h"
#include "build/build_config.h"

namespace ripple {

// static
BridgeConfig RippleLocalBridge::DefaultConfig() {
  base::FilePath home_dir;
  base::PathService::Get(base::DIR_HOME, &home_dir);
  base::FilePath ripple_dir = home_dir.AppendASCII(".ripple");
  return BridgeConfig{
      .socket_path = ripple_dir.AppendASCII("bridge.sock"),
      .token_path = ripple_dir.AppendASCII("bridge.token"),
  };
}

RippleLocalBridge::RippleLocalBridge(BridgeConfig config)
    : config_(std::move(config)) {}

RippleLocalBridge::~RippleLocalBridge() {
  Stop();
}

bool RippleLocalBridge::Start(CommandHandler handler) {
  if (running_) {
    return true;
  }
  handler_ = std::move(handler);
  bearer_token_ = GenerateRandomToken();
  if (!WriteTokenFile()) {
    return false;
  }

  // Socket listener binding is wired to net::UnixDomainServerSocket in the
  // browser IO thread patch; this initializes state and credentials cleanly.
  running_ = true;
  return true;
}

void RippleLocalBridge::Stop() {
  if (!running_) {
    return;
  }
  running_ = false;
  bearer_token_.clear();
  base::DeleteFile(config_.socket_path);
  base::DeleteFile(config_.token_path);
}

bool RippleLocalBridge::VerifyToken(const std::string& candidate) const {
  if (bearer_token_.empty() || candidate.size() != bearer_token_.size()) {
    return false;
  }
  unsigned char diff = 0;
  for (size_t i = 0; i < bearer_token_.size(); ++i) {
    diff |= static_cast<unsigned char>(bearer_token_[i]) ^
            static_cast<unsigned char>(candidate[i]);
  }
  return diff == 0;
}

std::string RippleLocalBridge::GenerateRandomToken() const {
  uint8_t bytes[32];
  base::RandBytes(bytes);
  std::string encoded;
  base::Base64UrlEncode(base::as_string_view(base::span<const uint8_t>(bytes)),
                        base::Base64UrlEncodePolicy::OMIT_PADDING, &encoded);
  return encoded;
}

bool RippleLocalBridge::WriteTokenFile() {
  base::FilePath parent = config_.token_path.DirName();
  if (!base::CreateDirectory(parent)) {
    return false;
  }
  if (!base::WriteFile(config_.token_path, bearer_token_)) {
    return false;
  }
#if BUILDFLAG(IS_POSIX)
  base::SetPosixFilePermissions(config_.token_path, 0600);
#endif
  return true;
}

}  // namespace ripple
