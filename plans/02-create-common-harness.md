# Plan 02 — `create-common-harness`: Central Orchestrator & `Ripplewright`

**Goal:** Build the single shared agent harness (`orchestrator/`) that normalizes **Claude Code**, **OpenCode**, **Codex**, and **Antigravity** (BYOS) and gives all four the same token-lean, SOTA browser + OS runtime.

Reference architecture: [`.agents/making-a-better-harness/`](file:///Users/santa24/Ripple%20Browser/.agents/making-a-better-harness/README.md) (`01`, `02`, `04`, `05.3`, `07`, `08`).

---

## 1. Core Daemon & Session Router (`orchestrator/src/core/`)
- [ ] **Append-only JSONL Tree Store:** Persist every thread as a tree of canonical events (`parentId`, `turn_start`, `message.delta`, `tool.call`, `tool.approval_required`, `tool.result`, `browser.signal`, `turn.completed`).
- [ ] **Git Worktree Manager + Dynamic Port Allocator:**
  - Spin up `.ripple/worktrees/<thread-id>` per coding thread to prevent `.git/index.lock` and file collisions.
  - Allocate isolated dev-server ports (`4100..4199`) and bind the thread's Helium Container tab to it.
- [ ] **Shadow-Git Checkpoints:** Snapshot worktree state before each turn for 1-click rollback in `agent-ui/`.
- [ ] **WebSocket / HTTP RPC Server:** Bind to `127.0.0.1` (token-authenticated) for `agent-ui/` and `ripple` CLI clients.

---

## 2. `Ripplewright` — Thin Playwright-Syntax JS REPL (`orchestrator/src/ripplewright/`)
Do **not** dump 30 MCP tool schemas into prompts. Expose **2 core surfaces** (`repl` + `bash`, plus an optional 4-tool minimal `Browser MCP` for sandboxed clients):
- [ ] **Multiplexed CDP Client (`Target.setAutoAttach({ flatten: true })`):**
  - Track `sessionId` across main pages and cross-origin **OOPIF iframes**.
  - Wrap CDP calls with target-crash/navigation abort handling and `10s` timeouts.
- [ ] **Aside-Style Compact Snapshotter (`page.snapshot()`):**
  - Merge `Accessibility.getFullAXTree` + `DOMSnapshot.captureSnapshot` hit-tests.
  - Collapse empty `generic`/`none` wrappers, elevate clickable `<div>`s, attach `focused`, `iframe` ID, and WebMCP (`navigator.modelContext`) tools if present.
  - Tag generation-scoped virtual refs (`f0:e1`, `f1:e4`) and fail fast with `browser_ref_stale` on DOM drift.
- [ ] **Playwright-Compatible API Subset:**
  - `page.goto`, `page.locator`, `page.getByRole`, `page.getByText`, `page.clickRef`, `page.fillRef`, `page.selectRef`, `page.evaluate`, `page.waitForResponse`, `page.screenshot({ som?: true })`.
- [ ] **Trusted Input, Dialogs, Files & Telemetry:**
  - `Input.dispatchMouseEvent` (with `mouseMoved` -> `mousePressed` -> `mouseReleased`) & `Input.insertText`.
  - `Page.setInterceptFileChooserDialog` + `DOM.setFileInputFiles`.
  - Non-blocking `Page.javascriptDialogOpening` guard + `Browser.setDownloadBehavior`.
  - Bounded console/network ring buffers (`page.getErrors()`, `page.getRequests()`) + header redaction + >4 KB artifact file offloading.
- [ ] **Async Steering Signals:** Return `[signals]` footer on every REPL call (`popup`, `download`, `dialog`, `console_error`, `mfa_detected`) and inject mid-turn steering events into `Session Router`.

---

## 3. Four BYOS `ProviderAdapter`s (`orchestrator/src/providers/`)
Implement one normalized `ProviderAdapter` interface + `AgentEvent` union across all 4 agents:
- [ ] **Claude Code Adapter:** `@anthropic-ai/claude-agent-sdk` (`query()`, `includePartialMessages: true`, `createSdkMcpServer()`, reusing `claude auth login`).
- [ ] **OpenCode Adapter:** `@opencode-ai/sdk` (`createOpencode()` / `client.event.subscribe()` over SSE).
- [ ] **Codex Adapter:** `@openai/codex-sdk` / `codex app-server` (`JSON-RPC 2.0` bidirectional streaming + approvals, reusing `codex login`).
- [ ] **Antigravity Adapter:** Lightweight Python worker wrapping `google-antigravity` (`Agent`, `LocalAgentConfig`, `response.thoughts` / `response.tool_calls`) over stdio JSON-lines.

---

## 4. Optional OS Computer-Use Fallback (`@trycua/cua-driver`, MIT)
- [ ] Embed `CuaDriver.createConfiguredWithAuthorizationHost(...)` (without AGPL `cua-perception`).
- [ ] Expose `computer` API inside `Ripplewright` (`listApps`, `getWindowState`, `click`, `typeText`, `zoom`) using `cua-driver`'s background-first ladder and `effect: confirmed | unverifiable | suspected_noop | refused` + `NotStarted | Completed | Unknown` retry safety.

---

## Exit Criteria
- [ ] All 4 providers run inside `orchestrator/` against one live Helium tab, sharing `Ripplewright`, worktrees, and `AgentEvent` streaming.
- [ ] System prompt + tool overhead stays **≤ 10K tokens** on Ripple Browser's side; background actions never steal user focus.
