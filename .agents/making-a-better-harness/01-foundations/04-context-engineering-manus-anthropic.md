# 01.4 — Context Engineering (Manus & Anthropic Long-Horizon Harnesses)

Aside's benchmarks (200-task **Odyssey** multi-site workflows; 100-task **BU-Bench-V1**) mirror the exact failure modes studied by **Manus** (*"Context Engineering for AI Agents"*) and **Anthropic** (*"Effective Harnesses for Long-Running Agents"*).

---

## 1. Inside One Context Window (Manus Principles)

1. **Protect the KV-Cache (Append-Only Prefix Stability):**
   - Never mutate the system prompt, tool definitions, or timestamps at the start of the prompt mid-session.
   - Any dynamic browser state (current URL, open tab list, active snapshot) must be appended as **new observation turns** or placed at the tail — keeping the prefix 100% cache-hit friendly (10x+ cost/latency savings on long browser loops).
2. **Mask Tools Instead of Adding/Removing Schemas:**
   - Mutating the `tools` array mid-conversation invalidates the KV-cache. Keep the tool surface tiny and static (Aside uses just **2 tools**: `REPL` + `bash`) and enforce state/permission rules via runtime errors or state descriptions.
3. **Dual-Form Tool Results (Compact + Offloaded File):**
   - Return a **minimal high-signal summary** into the LLM context (e.g., truncated AXTree + `saved full DOM/log to .ripple/artifacts/step-14.txt`).
   - If the agent genuinely needs deep logs, network payloads, or full HTML, it reads slices of that artifact file on demand via `bash` / `REPL`.
4. **Filesystem as External Memory:**
   - Rather than stuffing 15 pages of scraped comparison tables into chat history, have the agent write intermediate findings (`notes.md`, `candidates.json`) to the task's workspace folder and read them at synthesis time.

---

## 2. Across Context Windows (Anthropic Long-Horizon Principles)

For multi-hour tasks or 50+ step research/QA workflows that exceed a single context window:

1. **Initializer + Worker Split:**
   - First turn creates a structured plan/checklist artifact (`task-state.json` or `checklist.md`) inside the thread workspace.
   - Subsequent turns (or compacted continuations) execute **one sub-goal at a time**, verify it against the live browser, and update the progress file before moving on.
2. **Progress Log (`progress.txt` / JSONL checkpoints):**
   - Never rely on the model "remembering" which pages it already checked after compaction. Write explicit structured state: `visited_urls`, `verified_assertions`, `pending_steps`, `open_tab_refs`.
3. **Mandatory Verification Before Completion:**
   - Just as Anthropic forces coding agents to test via browser automation before marking a feature done, a browser harness should require an **after-action observation** (e.g., checking URL change, toast text, or DOM state) rather than trusting that a `click()` succeeded.
