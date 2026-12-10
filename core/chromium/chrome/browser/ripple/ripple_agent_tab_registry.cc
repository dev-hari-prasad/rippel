// Copyright 2026 The Ripple Browser Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ripple/ripple_agent_tab_registry.h"

#include <utility>

namespace ripple {

// static
RippleAgentTabRegistry* RippleAgentTabRegistry::GetInstance() {
  static base::NoDestructor<RippleAgentTabRegistry> instance;
  return instance.get();
}

RippleAgentTabRegistry::RippleAgentTabRegistry() = default;
RippleAgentTabRegistry::~RippleAgentTabRegistry() = default;

void RippleAgentTabRegistry::RegisterTab(content::WebContents* contents,
                                      AgentTabMetadata metadata) {
  if (!contents) {
    return;
  }
  tabs_[contents] = std::move(metadata);
}

void RippleAgentTabRegistry::UnregisterTab(content::WebContents* contents) {
  tabs_.erase(contents);
}

bool RippleAgentTabRegistry::IsAgentTab(const content::WebContents* contents) const {
  return tabs_.contains(contents);
}

std::optional<AgentTabMetadata> RippleAgentTabRegistry::GetMetadata(
    const content::WebContents* contents) const {
  auto it = tabs_.find(contents);
  if (it == tabs_.end()) {
    return std::nullopt;
  }
  return it->second;
}

void RippleAgentTabRegistry::SetBackgroundLocked(content::WebContents* contents,
                                              bool locked) {
  auto it = tabs_.find(contents);
  if (it != tabs_.end()) {
    it->second.background_locked = locked;
  }
}

}  // namespace ripple
