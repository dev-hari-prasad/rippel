# 01.3 — The T3 Code (`pingdotgg/t3code`) Control-Plane Pattern

Because Ripple Browser will ship with **Claude Code**, **Antigravity**, **OpenCode**, and **Codex** where users bring their own subscriptions (BYOS), **`pingdotgg/t3code`** provides the proven architectural pattern for the **central orchestrator layer**.

---

## 1. Control Plane vs. Agent Runtime

T3 Code separates three responsibilities that monolithic AI browsers dangerously mash together:
1. **The Model (Chef):** Anthropic, OpenAI, Google, or local Ollama weights.
2. **The Agent CLI / SDK (Kitchen):** `claude`, `codex`, `opencode`, `agy` — owning auth (`claude auth login`, `codex login`), model routing, and vendor-specific harnesses.
3. **The Control Plane (`orchestrator/` — Dining Room & Pass):** Manages threads, worktrees, diffs, approvals, and **browser context**, projecting them to a thin UI (`agent-ui/`).

**Rule for Ripple Browser:** `agent-ui/` must **never** hold API keys, spawn vendor CLIs directly from renderer JS, or parse vendor-specific JSON formats in React components. Everything crosses a single typed RPC boundary to `orchestrator/`.

---

## 2. Git Worktree Isolation for Parallel Agents

When a user runs 3 agents concurrently in Ripple Browser (e.g., Codex fixing a backend bug, Claude Code debugging CSS in a live Ripple tab, OpenCode writing tests):
- Each thread is bound to an isolated **`git worktree`** + branch (e.g., `.ripple/worktrees/<thread-id>`).
- Agents can edit files, run dev servers on separate ports, and verify different tabs in separate **Ripple Containers** without stepping on each other's working tree.
- Each turn produces an inspectable **turn-level diff checkpoint** so the user can review or roll back a single turn.

---

## 3. Multi-Client Sync & Out-of-Process Licensing Boundary

Running `orchestrator/` as a standalone local daemon (WebSocket + HTTP/RPC):
- Allows **Ripple Browser** (`agent-ui/` side panel), a **terminal CLI** (`ripple exec` / `ripple repl`), and optional mobile/secondary windows to attach to the same live session state.
- **Crucial for Ripple (GPL-3.0):** Keeping `orchestrator/` as a separate process communicating over WebSocket/CDP/MCP cleanly separates the GPL-3.0 Chromium shell (`core/` + `platforms/macos/`) from your external orchestrator and provider SDKs.

---

## 4. Provider Switching Mid-Thread

A killer UX advantage over single-vendor browsers (*Claude in Chrome*, *ChatGPT Atlas*):
- Because `orchestrator/` stores canonical thread history (inspired by `pi-mono`'s JSONL tree), a user can run Turn 1 with **Codex** (`@openai/codex-sdk`), hit a tricky frontend layout issue, and run Turn 2 in the **same browser workspace** with **Claude Code** (`@anthropic-ai/claude-agent-sdk`) — passing a compact summary + current tab snapshot without losing browser state.
