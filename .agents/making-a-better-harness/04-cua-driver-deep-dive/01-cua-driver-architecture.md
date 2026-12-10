# 04.1 — `cua-driver` Architecture & Platform Internals

Source: `https://cua.ai/cua-driver`, `trycua/cua` (`libs/cua-driver/README.md`, `concepts/how-cua-driver-works`, `concepts/platform-support`, `guides/browsers`, `guides/use-the-sdk`).

---

## 1. What `cua-driver` Actually Is

`cua-driver` is a standalone, **MIT-licensed Rust runtime** (with generated UniFFI bindings for TypeScript `@trycua/cua-driver` and Python `cua_driver`, plus a CLI `cua-driver` and MCP server `cua-driver mcp`). It needs **no Cua Spaces, no VM, and no sandbox** — it runs directly on the user's real macOS (14+), Windows, or Linux desktop.

**Crucial scoping:** Cua Driver explicitly states it is **the UI observation/action layer, NOT the agent harness**:
> *"The harness runs the model and the loop; Cua Driver turns each proposed step into an observation or an action on a real desktop, and reports what happened."*

---

## 2. How It Works Across Platforms

| OS / Display | Semantic Route | Background Input & Capture | Key Proven Limits |
| :--- | :--- | :--- | :--- |
| **macOS** | Accessibility API (`AXPerformAction`) | Scoped CoreGraphics (`CGEvent`) + SkyLight SPIs + `ScreenCaptureKit` per `CGWindowID` | Off-Space SwiftUI windows lose AX trees; needs TCC (Accessibility + Screen Recording) grants; `CuaDriver.app` daemon draws agent cursor overlay |
| **Windows** | UI Automation (`Invoke`) | Window messages (`PostMessage`) + `PrintWindow` to target `HWND` | Must run in interactive session (not Session 0) |
| **Linux X11** | AT-SPI | Window-addressed X11 input & capture (incl. `parallel_mouse_drag` via MPX/XI2) | Some toolkits reject synthetic background events; browser `browser_click` returns `browser_input_trust_unavailable` on Linux |
| **Linux Wayland** | AT-SPI | Compositor-specific (Sway/Mutter/niri/KWin/Hyprland plugin) | Raw background keys generally refuse; Chromium/Electron bind only the user's seat ("drive their pages with the browser tools") |

---

## 3. Built-In Browser Route (`browser_*` Tools)

`cua-driver` also ships a **CDP-backed browser module** bound to an exact native browser window (`pid`, `window_id`, `target_id`, `tab_id`):
- **`get_browser_state` (`semantic_v2`):** Returns an `outline` of visible content, interactive `refs` (e.g., `p1:7` tagged with `click`/`type`/`upload`/`pointer`), `content_refs` for `scope_ref` narrowing, and pagination via `snapshot.continuation`.
- **Trusted Background Input:** `browser_click`, `browser_type`, `browser_select`, `browser_pointer`, `browser_dialog`, `browser_set_input_files`, `browser_download`, `browser_navigate`.
- **Profile Isolation (`browser_prepare`):** Supports `isolated_new` / `isolated_named` profiles (`--use-mock-keychain` on macOS) or explicit attachment to an existing profile (`--grant existing-profile` + `AuthorizationHost` approval).
- **Important Restriction:** `browser_prepare` only launches **system-signed Chrome, Edge, system Linux Chromium, or Brave** (checking macOS code signature / Windows Authenticode / Linux root-owned paths). Unsupported browsers (Safari, Firefox, Tauri, WKWebView, unwhitelisted forks) return `browser_route_unavailable`.

---

## 4. SDK Integration Modes (`@trycua/cua-driver` / `cua_driver`)

- `CuaDriver.create()` — Connects to (or launches) `CuaDriver.app` daemon on macOS so agent cursor overlay and TCC permissions work; falls back to in-process if daemon absent (`{ embedded: true }` forces in-process).
- `createConfigured(options)` — Immutable permission ceiling & session TTLs.
- `createConfiguredWithAuthorizationHost(options, host)` — App callback that approves sensitive boundaries (like attaching to a logged-in profile).
- `createConfiguredWithActivityObserver(options, observer)` — Content-free telemetry (`tool`, `risk class`, `refusal code` — never arguments or images).
- `createPrivateWorker(options)` — Supervised child runtime over inherited pipes (closes cleanly when parent exits).
