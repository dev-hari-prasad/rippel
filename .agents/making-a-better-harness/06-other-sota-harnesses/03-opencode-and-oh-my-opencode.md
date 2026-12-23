# 06.3 — OpenCode & `oh-my-opencode` (Hooks, LSP & Async Subagents)

Aside explicitly credited **OpenCode** and **`oh-my-opencode`** (*"Stand on the shoulders of giants"*). Studying both reveals two patterns Ripple Browser should borrow directly.

---

## 1. OpenCode's Core Runtime Strengths

1. **Client-Server SSE Separation (`@opencode-ai/sdk`):**
   - OpenCode cleanly separates the headless server (`opencode serve`) from any UI (TUI, desktop app, or Ripple Browser's `agent-ui/`) via typed HTTP RPC + **Server-Sent Events (`client.event.subscribe()`)**.
2. **Unified Tool Registry (Local + MCP + LSP):**
   - OpenCode maps external MCP servers (stdio / SSE / Streamable HTTP) into the exact same internal tool abstraction as built-in tools.
   - **Lazy-spawned LSP clients** give agents IDE-grade `go_to_definition`, `find_references`, and compiler diagnostics without building bespoke parsers.

---

## 2. `oh-my-opencode` Patterns Worth Copying

1. **Lifecycle Hooks (`chat.params`, `chat.message`, `tool.execute.before/after`):**
   - Instead of cramming conditional rules into a monolithic static system prompt (which Aside warned causes hallucination), `oh-my-opencode` uses **lifecycle hooks** to inject context *only when triggered* (e.g., attaching staging-QA instructions only when the agent opens a `localhost` or `.staging.` URL).
   - `tool.execute.before` is the exact place to enforce Ripple Browser's URL allowlists, Vault policy checks, and `Final confirm` gates.
2. **Non-Blocking Background Subagents:**
   - Rather than having the main agent poll child tasks in a token-burning loop, background subagents run asynchronously in child sessions and wake the parent orchestrator via completion hooks/notifications when finished.
   - **Ripple Browser application:** One agent tab can research docs or watch a slow CI build in a background Ripple Container while the main coding agent keeps editing code in parallel.
