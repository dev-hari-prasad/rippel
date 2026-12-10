# 04.2 — Cua Driver's Action Ladder, Verification & Retry Safety

Even if Ripple Browser builds its own Playwright-syntax JS REPL (`Ripplewright`), **`cua-driver`'s action-verification contract** is one of the best-designed parts of `trycua/cua` and should be copied directly into our `orchestrator/`.

---

## 1. The 4-Rung "Background-First" Action Ladder

`cua-driver` enforces a strict escalation ladder so agents never steal the user's mouse/keyboard unless absolutely necessary:

1. **Rung 1 — Element, Background:**
   - Act by `element_token` (`AXPerformAction` on macOS, UIA `Invoke` on Windows, AT-SPI on Linux).
   - **Only rung the driver can self-verify** via accessibility read-back.
2. **Rung 2 — Pixel, Background:**
   - Act by `(x, y)` in window-local screenshot pixels (no screen origin math).
   - Used for custom controls or clicking to focus Chromium/Electron inputs before typing.
3. **Rung 3 — Page (Browser CDP Tools):**
   - For browser tabs, switch to `browser_*` tools acting directly on the DOM over CDP without raising the window.
4. **Rung 4 — Foreground (Last Resort):**
   - Explicit `delivery_mode: "foreground"`: briefly raises the window, sends physical input, and restores the prior frontmost app.
   - Required only for games, canvas/WebGL apps (e.g., Blender), or focus-polling apps. Never escalated automatically without caller intent.

---

## 2. Explicit Effect Reporting & Escalation Hints

A delivered OS/CDP event is **not** proof that the UI state changed (Electron, Catalyst, and React apps often swallow synthetic writes). Every action response in `cua-driver` returns:

- **`effect`:**
  - `confirmed` — verified via post-action accessibility read-back (`verified: true`)
  - `unverifiable` — event delivered, but target toolkit doesn't expose confirmation
  - `suspected_noop` — delivered, no observable change occurred
  - `partial` — partially applied
  - `refused` — rejected before sending (e.g., `stale_element_token`, `ambiguous_window_target`, `browser_ref_stale`)
- **`escalation`:** `{ recommended: "px" | "page" | "foreground", reason }` telling the agent/harness which rung to try next.

---

## 3. Crash & Timeout Retry Safety (`DriverError.ActionInterrupted`)

A subtle bug in almost all naive agent harnesses: if `click("Pay $500")` times out over IPC, a naive loop retries it and double-charges!

`cua-driver` classifies interrupted actions into 3 explicit states:
- `NotStarted` — safe to retry
- `Completed` — do not replay
- `Unknown` — **never replay blindly**; force an observation (`snapshot`) or independent postcondition check first!

**Takeaway for Ripple Browser:** Adopt `effect` (`confirmed | unverifiable | suspected_noop | refused`), `escalation` hints, generation-stamped stale-ref errors, and `NotStarted | Completed | Unknown` idempotency tracking in `orchestrator/`'s action executor.
