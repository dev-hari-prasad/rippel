# 08.3 — Token Budgeting, KV-Cache Stability & Tiered Model Routing

Browsing loops can easily burn 50K–200K tokens per task if snapshots, screenshots, and system prompts aren't budgeted strictly.

---

## 1. Hard Token Budgets to Enforce in `orchestrator/`

- **System prompt + tool definitions:** Target **≤ 10K tokens** (Aside's benchmark: 10K vs Claude Code's 20K). Keep static across turns so **provider KV-caches** hit 90%+ on long multi-step runs.
- **Per-snapshot target:** **≤ 1,500–3,000 tokens** via heuristic AXTree pruning + `scopeRef` pagination.
- **Auto-prune old snapshots in thread history:** Keep only the **last 1–2 raw page snapshots** in active context; compact older `snapshot()` tool outputs down to 1-line summaries (`[Turn 3 snapshot: github.com/pr/42 — clicked @e14 "Checks"]`) while preserving the full snapshot in the JSONL artifact log.
- **Image discipline:** Set `include_screenshot: false` on routine DOM/REPL turns; attach `1440x900` JPEG/WebP (capped around `1440px` max edge) only when visual inspection or CUA fallback is requested.

---

## 2. Tiered Model Routing (Inside BYOS Subscriptions & Local Models)

Because users connect **multiple providers** in Ripple Browser, `orchestrator/` can route sub-tasks to the right cost/latency tier:
1. **Main Reasoning & Planning Turns:** User's primary frontier agent (**Claude Code**, **Codex**, **Antigravity**, or **OpenCode**).
2. **High-Frequency Utility Tasks (Optional Local/Fast Tier):**
   - Generating local memory embeddings / summarizing visited tabs -> local model (`Ollama` / `LM Studio`) or fast mini model.
   - Branch summarization during compaction (`pi-mono` `generateBranchSummary`).
   - Simple repetitive Routine threshold checks (wake frontier agent only when a metric/UI anomaly is detected).
