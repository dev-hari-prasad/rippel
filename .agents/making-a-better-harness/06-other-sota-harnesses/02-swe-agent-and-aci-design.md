# 06.2 — SWE-agent, `mini-swe-agent` & Agent-Computer Interface (ACI)

**SWE-agent** coined the term **ACI (Agent-Computer Interface)**: designing tools and outputs specifically for how LLMs read and err — rather than giving models raw human CLI tools (`vim`, `cat`, `less`).

---

## 1. Core ACI Lessons That Apply Directly to Browser Harnesses

1. **Windowed / Paginated Views Instead of Full Dumps:**
   - SWE-agent's file viewer shows 100 lines at a time with explicit scroll commands (`scroll_down`, `goto_line`) and line numbers, preventing a 5,000-line file from wiping out context.
   - **Browser equivalent (`Ripplewright`):** Paginated `snapshot({ scope_ref, cursor })` and `get_console_logs({ tail: 30 })` instead of dumping entire DOMs or 10,000-line HAR traces.
2. **Immediate Pre-Execution Guardrails (Syntax Linting):**
   - SWE-agent intercepts file edits with a linter *before* accepting the edit, returning exact line/syntax errors immediately so the model fixes typos in 1 turn instead of wasting test runs.
   - **Browser equivalent:** Validate JS REPL syntax (`esbuild` / `acorn` parse check) and check `stale_ref` *before* dispatching mouse/keyboard actions to a webpage.
3. **Explicit State Reminders on Every Turn:**
   - SWE-agent appends a short status footer (`cwd`, open file, line window) after tool outputs.
   - **Browser equivalent:** Append a 2-line `[browser state]` footer (`active tab`, `url`, `open dialogs`, `pending downloads`).

---

## 2. `mini-swe-agent` & The 100-Line Radical Minimalism Lesson

`mini-swe-agent` proved that stripping away complex multi-agent planners, abstract tool routers, and enterprise scaffolding down to a **~100-line bash loop** inside a clean Git worktree frequently **matches or beats bloated frameworks**.
- **Rule for Ripple Browser:** Keep `orchestrator/`'s core loop and `Ripplewright`'s surface ruthlessly small. Add complexity only when eval benchmarks prove an actual failure mode.
