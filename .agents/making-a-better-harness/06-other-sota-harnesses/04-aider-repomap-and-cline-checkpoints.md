# 06.4 — Aider's Repo Map & Cline's Workspace Checkpoints

Because Ripple Browser is a **coding-first AI browser** ("T3 Code in a browser"), `orchestrator/` also needs code-navigation and workspace-safety primitives proven in **Aider** and **Cline**.

---

## 1. Aider's Tree-sitter + Personalized PageRank Repo Map

When Claude Code, Codex, OpenCode, or Antigravity debugs a web app alongside a live Ripple Browser tab, full-repo context matters:
- **How Aider does it in ~1,000 tokens:**
  1. Parse source files with **Tree-sitter** (cached by `mtime` in SQLite) to extract symbol definitions and call/import references.
  2. Build a file-dependency graph and run **Personalized PageRank** biased toward files active in the current thread (or linked from stack traces / failing network routes in the browser!).
  3. Binary-search fit the top-ranked class/function signatures into a compact ~1K-token map.
- **Browser-augmented twist for Ripple Browser:** When the user clicks **"Debug this page error"** in `agent-ui/`, feed the failing React component name or API endpoint path from `CDP Bridge` as the **PageRank seed vector** — instantly surfacing the exact backend/frontend files to the active agent!

---

## 2. Aider's Diff Formats (`SEARCH/REPLACE` vs Unified Diffs)

- Whole-file rewrites waste output tokens and risk truncating untouched code.
- `SEARCH/REPLACE` blocks (`<<<<<<< SEARCH ... ======= ... >>>>>>> REPLACE`) with whitespace-tolerant fuzzy matching remain the highest-reliability edit format across frontier and open-weights models.

---

## 3. Cline's Shadow-Git Checkpoints (Safety Net for Multi-Turn Loops)

- **Mechanism:** Before every tool execution (or turn), Cline records a lightweight Git tree/snapshot in an isolated shadow repo (never polluting the user's real `.git` commit history!).
- **UX in Ripple Browser (`agent-ui/`):** Give every turn in the thread timeline a **1-click "Restore Workspace + Tab State"** button backed by `orchestrator/`'s shadow-Git checkpoints + `git worktree`.
