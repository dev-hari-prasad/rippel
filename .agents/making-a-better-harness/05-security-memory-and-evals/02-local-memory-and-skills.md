# 05.2 — Local-First Memory, Skills, History Lookup & Routines

In Aside's architecture (*Aside vs. Claude in Chrome*, *Aside for Developers*), memory and skills are **portable across model providers** because they live in plain local files owned by the browser workspace, not inside OpenAI or Anthropic's cloud.

---

## 1. Portable Markdown Memory (Model-Agnostic)

- **Why cloud memory fails in a multi-agent browser:** If your workflow rules live in Claude Cowork memory, Codex and OpenCode can't see them.
- **Aside's pattern:**
  - Store user/project memory as **human-editable Markdown files** on disk (e.g., `~/.ripple/memory/*.md` and `<project>/.ripple/memory/*.md`), indexed with lightweight **local embedding models** for semantic retrieval.
  - Because `orchestrator/` owns memory injection, switching from Claude Code to Codex or OpenCode keeps the exact same workspace context, preferred formatting, and site quirks.

---

## 2. Progressive Skills (Team-Shared Browser Procedures)

- A **Skill** is a local Markdown runbook (`SKILL.md`) describing repeatable browser procedures (e.g., *"Staging QA Checklist"*, *"Datadog Incident Triage"*, *"Release Rollout Audit"*).
- **Progressive disclosure:** Only skill names + 1-line descriptions sit in the initial context; the full `SKILL.md` loads only when the user or agent invokes that skill — preventing prompt bloat while encoding exact dashboard URLs, safety stops, and output formats.

---

## 3. History Lookup vs. Continuous Context Awareness

- **History Lookup (on-demand):** Searches visited page titles/URLs/snippets locally (`"Which pricing page did I check last week?"`). Zero privacy leak to cloud models until explicitly queried.
- **Context Awareness (opt-in, off by default):** Periodic background capture of active work context. Keeping this **explicitly opt-in** matches Ripple's consent-first privacy ethos.

---

## 4. Routines & Background Monitors

Aside highlighted **Routines** for developer toil:
- Scheduled / cron-triggered background browser checks running in a silent Ripple Container (`1440x900`), e.g.:
  - Check rollout error-rate dashboard every 30 min after deploy; wake the user or notify Slack/Discord only if a threshold trips.
  - Watch a long CI build and draft a failure-triage PR comment when a check turns red (always stopping before posting/mutating production).
