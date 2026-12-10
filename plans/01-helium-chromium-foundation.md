# Plan 01 — Helium Chromium Foundation & Basic Browser Features

**Goal:** Turn `core/` (`imputnet/helium`) + `platforms/macos/` into a buildable **Ripple Browser** shell with the minimal C++/UI hooks required by the agent harness.

---

## 1. Branding, Packaging & CI Verification
- [ ] Configure GitHub remote and run a baseline **Build macOS binaries of Helium** workflow (`workflow_dispatch`) to verify `.dmg` creation end-to-end.
- [ ] Update product branding/icons in `platforms/macos/resources/` and `core/patches/helium/core/change-chromium-branding.patch` (`Ripple Browser`, bundle ID, Sparkle feed placeholder).
- [ ] Add `platforms/linux/` (from `imputnet/helium-linux`) once macOS CI is green so Blacksmith Ubuntu runners can also build fast Linux binaries.

---

## 2. Minimal C++ Agent Hooks (`core/chromium/chrome/browser/ripple/`)
Following `core/CONTRIBUTING.md`, put new C++ files in `core/chromium/` and keep upstream `.patch` edits razor-thin:

1. **`RippleLocalBridge` (Authenticated CDP Socket):**
   - Expose internal `DevToolsAgentHost` over a local Unix domain socket (`~/.ripple/bridge.sock`) protected by a per-launch random bearer token (`~/.ripple/bridge.token`, `0600` perms).
   - **No `--remote-debugging-port` flags**, **no yellow "started debugging this browser" infobar**, and **no unauthenticated loopback TCP port**.
2. **`RippleBackgroundTabGuard` (Zero Focus Steal):**
   - Tag agent-opened `WebContents` via `RippleAgentTabRegistry`.
   - Suppress OS window raise, `ActivateContents()`, and unsolicited popup steals for agent-owned tabs so the user's cursor and keyboard stay undisturbed.
3. **`RippleViewportOverride` (`1440x900` Virtual Layout):**
   - Force background agent-owned `WebContents` to lay out and paint at a locked `1440x900` viewport regardless of physical window resizing.
4. **Helium Containers Binding:**
   - Expose IPC commands on `RippleLocalBridge` to create/list/open tabs inside a specific **Helium Container** (`core/chromium/brave/browser/containers/`) or an ephemeral **Incognito partition**.

---

## 3. Side Panel & Split View Host for `agent-ui/`
- [ ] Wire `chrome://ripple-agent` (or `chrome-untrusted://ripple-agent` pointing to `agent-ui/` bundle / local dev server in dev mode) into Helium's existing `SidePanel` (`core/patches/helium/ui/side-panel.patch`, `side-panel-webui-general.patch`).
- [ ] Wire a global keyboard shortcut (via `custom-keyboard-shortcuts.patch`, e.g., `Cmd+L` / `Cmd+Shift+A`) to toggle the Ripple Agent Side Panel or open it in Split View (`multi-contents-view.patch`).

---

## Exit Criteria
- [ ] CI builds a signed/unsigned macOS `.dmg` from `main`.
- [ ] `orchestrator/` can connect to `~/.ripple/bridge.sock`, open a background tab in a named Helium Container at `1440x900` without stealing focus, and open `agent-ui/` in the Side Panel.
