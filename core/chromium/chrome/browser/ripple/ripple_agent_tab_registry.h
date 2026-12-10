// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_RIPPLE_AGENT_TAB_REGISTRY_H_
#define CHROME_BROWSER_RIPPLE_RIPPLE_AGENT_TAB_REGISTRY_H_

#include <optional>
#include <string>

#include "base/containers/flat_map.h"
#include "base/no_destructor.h"

namespace content {
class WebContents;
}

namespace ripple {

struct AgentTabMetadata {
  std::string thread_id;
  std::string container_id;
  bool incognito = false;
  bool background_locked = true;
};

// Tracks WebContents instances created or claimed by the Ripple orchestrator.
class RippleAgentTabRegistry {
 public:
  static RippleAgentTabRegistry* GetInstance();

  RippleAgentTabRegistry(const RippleAgentTabRegistry&) = delete;
  RippleAgentTabRegistry& operator=(const RippleAgentTabRegistry&) = delete;

  void RegisterTab(content::WebContents* contents, AgentTabMetadata metadata);
  void UnregisterTab(content::WebContents* contents);
  bool IsAgentTab(const content::WebContents* contents) const;
  std::optional<AgentTabMetadata> GetMetadata(
      const content::WebContents* contents) const;
  void SetBackgroundLocked(content::WebContents* contents, bool locked);

 private:
  friend class base::NoDestructor<RippleAgentTabRegistry>;
  RippleAgentTabRegistry();
  ~RippleAgentTabRegistry();

  base::flat_map<const content::WebContents*, AgentTabMetadata> tabs_;
};

}  // namespace ripple

#endif  // CHROME_BROWSER_RIPPLE_RIPPLE_AGENT_TAB_REGISTRY_H_
