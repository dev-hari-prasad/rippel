# 03.1 — Blink & Chromium Patches: Why Owning Ripple Is a Superpower

Most AI browser wrappers (extensions or external Playwright/Puppeteer scripts) hit hard walls imposed by stock Chrome. Owning **`core/` (Ripple's Chromium patchset)** lets Ripple Browser solve problems at the **Blink / Browser UI C++ layer** that extensions and external drivers simply cannot fix.

---

## 1. Three Critical Chromium/Blink Patches Identified From Aside

### Patch 1: Silent Background Agent Tabs (Zero Focus Steal)
- **Stock Chromium behavior:** Calling `window.open()`, creating a tab, activating DevTools/extensions, or triggering certain file/permission prompts raises the window or steals focus from the tab the user is typing in.
- **What Aside patched:** Modified Chromium/Blink so tabs owned by an agent session:
  - Open and render **in the background** without activating or raising the OS window.
  - Suppress unexpected popups/window-activation requests (`FocusWindow`, `ActivateContents` gated by an agent-tab flag).
  - Never hijack the user's keyboard focus or physical mouse cursor.

### Patch 2: Locked `1440x900` Virtual Viewport on Background Agent Tabs
- **Stock Chromium behavior:** Hidden/background tabs either throttle timers/RAF heavily or inherit the physical `BrowserView` dimensions (which change every time the user resizes their browser window).
- **What Aside patched:**
  - Force background agent-owned `WebContents` / Blink `Page` to lay out and paint at a fixed **`1440x900`** virtual viewport regardless of the user's actual window size.
  - Keep compositor frames/animations active enough for screenshots (`Page.captureScreenshot`) and CUA models without flickering the visible UI.

### Patch 3: Anti-Bot & Clean Fingerprint Hygiene
- **Ripple's existing advantage:** Ripple (`core/patches/`) already strips Google telemetry, reporting APIs, Safe Browsing pings, and unused Google services.
- **What to preserve / harden:**
  - Ensure **no `navigator.webdriver = true`** flag is injected (unlike Playwright/Puppeteer launch defaults).
  - Keep Ripple's native TLS/HTTP2/canvas/WebGL behavior intact (remember Ripple's `ripple_noise` exists — test whether canvas/audio noise helps or hurts specific login flows, and let agent containers disable synthetic noise if a site checks hardware consistency).

---

## 2. How to Land These Cleanly in Ripple Browser (`core/` + `platforms/macos/`)

Follow Ripple's quilt patch rules (`core/CONTRIBUTING.md`):
1. Put new C++ helpers (e.g., `AgentTabManager`, `AgentViewportOverride`) under `core/chromium/chrome/browser/ripple/` instead of stuffing new files inside `.patch` diffs.
2. Keep `.patch` edits to upstream Chromium (`WebContentsImpl`, `RenderWidgetHostViewMac`, `BrowserNavigator`, `TabStripModel`) minimal and focused so rebasing future Chromium versions (e.g., 159 → 160) stays fast.
3. Expose an explicit visual indicator in Ripple's tab strip / side panel (like a subtle blue badge/pulse on agent-owned tabs and a live mini-preview in `agent-ui/`) so the user can always watch or take over an agent tab in one click.
