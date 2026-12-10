# 01.2 — `pi-mono/core` & Minimal Event-Driven Loops

Aside explicitly built its harness on **`pi-mono/core`** (Mario Zechner / `badlogic`, now `earendil-works/pi`), adding compaction, skills, hooks, sandbox, REPL, bash, and browser automations on top. Understanding why `pi-mono` works so well explains why Aside's harness stayed clean, fast, and debuggable.

---

## 1. Radical Simplicity of the Core Loop (`pi-agent-core`)

Rather than deep framework inheritance hierarchies or multi-agent graph DSLs, `pi-agent-core` keeps the core loop in a few hundred lines of TypeScript:

```text
User / Steering Input
  └──▶ LLM Call (streamed)
         ├── tool_call(s) ──▶ Execute Tool(s) ──▶ Emit tool_execution_* events ──▶ Loop
         └── final assistant message ──▶ turn_end
```

### Lifecycle Events
Every transition emits strongly-typed events:
- `turn_start` / `turn_end`
- `message_update` (streaming text & thinking deltas)
- `tool_execution_start` / `tool_execution_update` / `tool_execution_end`

Because the loop is pure event-driven state, **one core engine powers multiple frontends** without duplicating logic:
- **Interactive UI** (browser side panel in Ripple Browser)
- **Headless RPC** (JSON-lines over stdio/WebSocket)
- **Batch / CI Runner** (print mode for evals & routines)

---

## 2. Steering & Follow-Up Queues (Critical for Browser Agents)

Browser environments are **asynchronous** — popups open, downloads start, a background tab crashes, or the user types a correction while a multi-step script is still executing.

`pi` solves this with **steering and follow-up queues** right inside the loop:
- **Steering messages** are injected *between* tool calls in the active loop (allowing the browser harness to report `"Popup opened on tab 4"` or the user to say `"Stop, pick the second option instead"` without aborting the session).
- **Follow-up queues** hold the next user turn cleanly behind active tool execution.

---

## 3. Durable Append-Only JSONL Tree Sessions

Instead of storing conversation history as a flat mutable array:
- Every turn, tool call, and result is appended to an **append-only JSONL file**.
- Sessions form a **tree** (each entry points to `parentId`).
- Rolling back a bad browser action, editing an earlier prompt, or trying an alternate provider (e.g., retrying a failed Codex turn with Claude Code) **forks a branch** in the tree without destroying history.

---

## 4. Cut-Point Compaction & Branch Summarization

When approaching the context limit (`packages/agent/src/harness/compaction/`):
- **Boundary-aware cut points:** Compaction splits spans around user-message boundaries so active reasoning and tool pairs aren't torn in half.
- **Tool-output pruning first:** Old verbose tool outputs (e.g., older page snapshots) are summarized or replaced with compact references while keeping the most recent state verbatim.
- **Branch summarization (`generateBranchSummary`):** When switching branches or models with smaller context windows, older turns condense into a structured state summary.

---

## How Ripple Browser Should Apply This

Even though Ripple Browser delegates model execution to **Claude Code**, **OpenCode**, **Codex**, and **Antigravity**, our `orchestrator/` **Session Router** should adopt `pi-mono`'s session model:
- Store Ripple Browser thread state as **append-only JSONL trees** in `orchestrator/` (so switching providers mid-thread preserves a clean, inspectable canonical log).
- Normalize all 4 provider streams into `pi`-style lifecycle events (`turn_start`, `message_delta`, `tool_start`, `tool_end`, `turn_end`).
- Support **steering injection** so browser events (MFA prompts, new popups, finished downloads) can steer active sessions cleanly.
