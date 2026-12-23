# 04.3 — Verdict: Can Ripple Browser Build on Top of `cua-driver`?

## Short Answer
**Yes — as the native OS / Computer-Use substrate inside `orchestrator/`, NOT as your raw 25-tool browser prompt.**

---

## 1. Benchmark & Architectural Reality Check

Look at the November 2026 **Cua Driver Bench** results (run by Scale on `AgentEnv` across 90 foreground + background macOS trials):
- **Claude Opus 5.5 + `cua-driver` (raw MCP tools):** `67/90` (**74.4%**)
- **Claude Opus 5.5 + Aside Computer Use (Playwright/JS REPL + stabilized AXTree):** `88/90` (**97.8%**, **+23.3%p** lead)
- **Cost & Speed:** Aside Computer Use with GPT-6 Luna was **~208x cheaper per full pass** than Opus 5.5 on raw `cua-driver`, and Aside with Sonnet 5.5 was **~6x faster** than Codex Computer Use.

### Why Aside Beat Raw `cua-driver` (and What That Means for Us)
1. **Browser Control:** `cua-driver`'s `browser_*` tools use a multi-tool JSON MCP schema (`browser_click`, `browser_type`, `get_browser_state`, etc.) and attach externally to stock Chrome/Edge/Brave. Aside owns its Chromium fork (patching Blink for background `1440x900` agent tabs) and exposes a **2-tool Playwright-syntax JS REPL** (`Asidewright`), eliminating 15K+ schema tokens and multi-turn round-trips.
2. **Where `cua-driver` Shines:** Cua Driver already solved the brutal cross-platform **OS desktop automation** layer (macOS SkyLight/AX/ScreenCaptureKit, Windows UIA/PostMessage, Linux AT-SPI/X11/Wayland, floating agent cursor, `AuthorizationHost`, and verification semantics) under an **MIT License**!

---

## 2. Licensing Check (Verified From `trycua/cua`)

| Component | License | Safe for Ripple Browser? |
| :--- | :--- | :--- |
| **`cua-driver` core, `@trycua/cua-driver`, `cua_driver`, CLI, MCP** | **MIT** (`LICENSE.md`) | **Yes** — 100% compatible with Ripple Browser (both OSS GPL-3.0 and external orchestrator) |
| **`cua-spaces` & `cua-driver-bench`** | **FSL-1.1-MIT** (source-available, converts to MIT after 2 years; no competing hosted service) | Not needed for Ripple Browser; don't bundle |
| **`cua-perception` / `cua-som` (OmniParser)** | **AGPL-3.0-only** (`cua-perception` icon detector) | **Skip it** unless you want AGPL-3.0 network-source obligations — use vision-capable frontier models or DOM `Set-of-Mark` instead |

---

## 3. Recommended Hybrid Architecture for Ripple Browser

Build **`orchestrator/`** using **`@trycua/cua-driver` + Ripple CDP** in two complementary layers:

1. **In-Browser Primary Layer (`Ripplewright` — Playwright-syntax JS REPL + compact AXTree):**
   - Connects directly to Ripple Browser (Ripple) over our authenticated internal CDP bridge (zero focus steal, locked `1440x900` background agent tabs, Ripple Containers).
   - Gives Claude Code, OpenCode, Codex, and Antigravity a **Playwright-identical JS REPL** + `snapshot()` (`@e1` refs) + `fill_secret()` (Vault).
2. **OS / Desktop Fallback Layer (`@trycua/cua-driver` — MIT):**
   - Embedded via `CuaDriver.createConfiguredWithAuthorizationHost(...)` inside `orchestrator/` (using the MIT runtime without `cua-perception`).
   - Exposed in the same JS REPL as a `computer` API (just like Aside's `computer` API!) so agents can automate native macOS file pickers, Xcode/iOS Simulator, Slack, Excel, or Finder in the background when a workflow leaves the browser!
   - *(Optional PR/fork tweak on `cua-driver` if we also want `cua-driver`'s `browser_prepare` to recognize Ripple Browser's macOS bundle signature — easy since `cua-driver` is MIT!)*
