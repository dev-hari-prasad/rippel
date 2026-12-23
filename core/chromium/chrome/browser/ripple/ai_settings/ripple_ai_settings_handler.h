// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_AI_SETTINGS_RIPPLE_AI_SETTINGS_HANDLER_H_
#define CHROME_BROWSER_RIPPLE_AI_SETTINGS_RIPPLE_AI_SETTINGS_HANDLER_H_

#include <memory>
#include <optional>
#include <string>

#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "content/public/browser/web_ui_message_handler.h"

namespace network {
class SimpleURLLoader;
}

namespace ripple {

// Backs the native AI page at ripple://settings/ai.
//
// Ripple's agent service (the Go `ripple-orchestrator`, bundled next to the
// browser executable) is owned by the browser: the first request starts it
// if it is not already running, and it exits by itself when the browser
// does. The page never talks to it directly. It sends
// `rippleAgentRequest(method, path, body)` here, and the browser process
// makes the loopback request with the service's per-launch token, so neither
// the token nor CORS/CSP rules are involved in the renderer. API keys pass
// through to the service, which keeps them in the macOS Keychain.
class RippleAiSettingsHandler : public content::WebUIMessageHandler {
 public:
  RippleAiSettingsHandler();
  RippleAiSettingsHandler(const RippleAiSettingsHandler&) = delete;
  RippleAiSettingsHandler& operator=(const RippleAiSettingsHandler&) = delete;
  ~RippleAiSettingsHandler() override;

  // content::WebUIMessageHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override {}
  void OnJavascriptDisallowed() override;

 private:
  struct PendingRequest {
    std::string callback_id;
    std::string method;
    std::string path;
    std::string body;
  };

  void HandleAgentRequest(const base::ListValue& args);
  void OnServiceReady(PendingRequest request,
                      std::optional<base::DictValue> connection);
  void OnResponse(std::string callback_id,
                  std::unique_ptr<network::SimpleURLLoader> loader,
                  std::optional<std::string> body);
  void Reply(const std::string& callback_id,
             int status,
             const std::string& body);

  base::WeakPtrFactory<RippleAiSettingsHandler> weak_factory_{this};
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_AI_SETTINGS_RIPPLE_AI_SETTINGS_HANDLER_H_
