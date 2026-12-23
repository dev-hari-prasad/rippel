# 07.5 — Wiring `Ripple Browser` Into Ripple's UI & Containers (`core/`)

Concrete mapping from our cloned `core/` (`imputnet/helium`) codebase to Ripple Browser's native UI and Chromium integration points.

---

## 1. Relevant Ripple Patches & Modules Already in `core/`

Inspecting `core/patches/ripple/ui/` and `core/chromium/` shows Ripple already built much of the chrome layout Ripple Browser needs:

| Ripple Feature | Exact Path in `core/` | How Ripple Browser Uses It |
| :--- | :--- | :--- |
| **Side Panel** | `core/patches/ripple/ui/side-panel.patch`, `side-panel-webui-general.patch`, `core/patches/ripple/settings/simplify-side-panel-position.patch` | Host `agent-ui/` inside Ripple's rounded, resizable side panel (or dedicated split pane) |
| **Split View & Multi-Contents** | `core/patches/ripple/ui/split-view.patch`, `multi-contents-view.patch` | Let the user view a live webpage/dev server side-by-side with `agent-ui/` or an agent-controlled tab |
| **Vertical Tabs & Compact Layout** | `core/patches/ripple/ui/layout/vertical.patch`, `compact.patch`, `zen-mode.patch` | Power-user workspace layout ideal for juggling 10+ research/dev tabs & agent threads |
| **Ripple Containers** | `core/chromium/brave/browser/containers/`, `core/patches/brave/containers/` | Bind each agent thread to an isolated `StoragePartition` container without launching extra browser processes |
| **Custom Keyboard Shortcuts** | `core/patches/ripple/core/custom-keyboard-shortcuts.patch` | Bind global shortcut (e.g., `Cmd+K` / `Cmd+L`) to open/focus `agent-ui/` and toggle `Final confirm` |

---

## 2. Recommended Ripple Browser C++ Additions (`core/chromium/chrome/browser/ripple/`)

Keep upstream `.patch` diffs tiny by placing new C++ code in `core/chromium/` (per `core/CONTRIBUTING.md`) and hooking minimally:
1. **`RippleAgentTabRegistry`:** Tracks `WebContents*` owned by active agent sessions; marks tabs in `TabStripModel` with a subtle agent status indicator.
2. **`RippleBackgroundTabGuard`:** Blocks `ActivateContents()` / OS window focus stealing when an agent tab navigates, opens a popup, or triggers internal CDP.
3. **`RippleViewportOverride`:** Forces agent-owned background `WebContents` to lay out at **`1440x900`** regardless of physical `BrowserView` size (Aside's key Blink insight).
4. **`RippleLocalBridge`:** Exposes an authenticated local Unix domain socket (per-launch random token in `~/.ripple/bridge.sock`) talking CDP/tab-control directly to `orchestrator/` — zero `--remote-debugging-port` flags, zero "debugging this browser" infobar.
