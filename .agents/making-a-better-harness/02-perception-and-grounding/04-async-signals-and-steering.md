# 02.4 — Async Browser Signals & Mid-Turn Steering

Traditional `request -> response` browser tools (like basic Playwright MCP) are **blind to asynchronous browser events** that happen between tool calls — leading to agents clicking dead tabs, missing file downloads, or hanging on `alert()` dialogs.

---

## 1. What `Asidewright` Calls "Agent Signals"

In Aside's harness, the CDP listener continuously monitors browser-level events and injects **steering messages** into the active agent turn (enabled by `pi-mono`'s steering queue):

| Async Browser Event | CDP / Chromium Source | Steering Signal Injected |
| :--- | :--- | :--- |
| **Popup / new tab opened** | `Target.targetCreated` | `[signal] New tab t4 opened from t2 (url: ...)` |
| **Tab closed / crashed** | `Target.targetDestroyed`, `Inspector.targetCrashed` | `[signal] Tab t4 closed unexpectedly` |
| **File download started / finished** | `Browser.downloadWillBegin`, `Browser.downloadProgress` | `[signal] Download started: report.csv -> /tmp/... (completed, 42 KB)` |
| **JS Dialog (`alert`/`confirm`/`beforeunload`)** | `Page.javascriptDialogOpening` | `[signal] Blocking dialog (confirm): "Leave site?" — call handleDialog()` |
| **MFA / Passkey / CAPTCHA wall** | Heuristic + `WebAuthn` / form detector | `[signal] Human verification required on t2 — pausing for user` |
| **Console error / 5xx network spike** | `Runtime.exceptionThrown`, `Network.responseReceived` | `[signal] Page threw TypeError + HTTP 500 on POST /api/checkout` |

---

## 2. Why Blocking Dialogs & Downloads Break Naive Agents

- **JS Dialog Trap:** When `alert()` or `beforeunload` fires in Chromium, **all `Runtime.evaluate` and `DOM.*` CDP commands on that page hang indefinitely** until `Page.handleJavaScriptDialog` is called!
- **Solution in `orchestrator/`:** `Ripplewright`'s CDP session manager must listen to `Page.javascriptDialogOpening` asynchronously, emit a steering signal immediately (and/or apply a configurable auto-dismiss policy or surface a prompt in `agent-ui/`), and enforce strict per-CDP-call timeouts so the agent never deadlocks.

---

## 3. Mapping Signals Into `orchestrator/`'s Unified `AgentEvent` Stream

Because Ripple Browser drives **4 external agents** (**Claude Code**, **OpenCode**, **Codex**, **Antigravity**):
- **In interactive JS REPL (`Ripplewright`):** Attach a concise `[signals]` footer to every REPL execution result summarizing any popups, downloads, console errors, or URL redirects that occurred during that snippet!
- **Between turns (`Session Router`):** When an async event occurs while an agent is streaming or paused (e.g., user completed an MFA check in the Helium tab), push a steering notification into the active adapter (`codex app-server` message, `claude-agent-sdk` follow-up turn, or `opencode` prompt).
