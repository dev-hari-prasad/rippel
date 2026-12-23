# Plan 04 — `agent-ui/` & Essential First-Release Browser Features

**Goal:** Deliver the minimal, high-craft "T3 Code in a browser" workspace (`agent-ui/`) plus the foundational UX features needed for daily use with Claude Code, OpenCode, Codex, and Antigravity.

---

## 1. Core `agent-ui/` Side Panel & Split Workspace
- [ ] **Thread & Worktree Sidebar:** Create/switch threads (each bound to a repo path, `git worktree`, and Ripple Container).
- [ ] **Provider Switcher (Mid-Thread BYOS):** Dropdown per turn (`Claude Code`, `OpenCode`, `Codex`, `Antigravity`) showing local auth status (`claude auth login`, `codex login`, etc.) and model selection.
- [ ] **Unified Streaming Timeline:** Render `AgentEvent` deltas (`thinking`, `message.delta`, compact `tool.call` pills, `browser.signal` badges, and turn-level Git diffs).
- [ ] **Live Agent Tab Preview & Handoff:**
  - Embedded mini-preview (or 1-click Split View toggle) showing what the background `1440x900` agent tab is doing.
  - **"Pause / Take Over"** button so the user can jump in for MFA, passkeys, or puzzle CAPTCHAs and click **"Resume Agent"** in the exact same session.

---

## 2. Essential Safety & Recovery UX
- [ ] **`Final confirm` Toggle & Tier-3 Approval Cards:** Interactive Approve/Deny card in `agent-ui/` before checkout submissions, form posts, deletions, `git push`, or `vault` card fills.
- [ ] **1-Click Turn Rollback:** Restore worktree files via shadow-Git checkpoints + reopen/reset the thread branch.
- [ ] **Token & Cost Telemetry Pill:** Show live context usage & KV-cache/snapshot token counts per turn so users spot context bloat early.

---

## 3. Portable Memory, Skills & Routines (MVP)
- [ ] **Local Markdown Memory (`~/.ripple/memory/` + `<repo>/.ripple/memory/`):** Plain editable `.md` files injected selectively across all 4 providers (plus optional local embeddings later).
- [ ] **Skills (`SKILL.md`) Runner:** Support progressive-disclosure `SKILL.md` runbooks (e.g., `/qa-staging`, `/triage-ci`, `/release-check`) in `agent-ui/` + `orchestrator/`.
- [ ] **History Lookup Tool:** On-demand search over Ripple's local history (`SQLite` read-only query) without continuous background surveillance.

---

## 4. Internal Harness Eval Suite (`evals/`)
- [ ] Build 15+ local HTML/React test fixtures (Shadow DOM, OOPIFs, `alert()`/`confirm()`, file uploads/downloads, login + Vault redaction, delayed modals, `<canvas>` CUA fallback).
- [ ] Track pass rate, median turns, token usage per pass, and background focus-steal assertions on every `orchestrator/` PR.

---

## Exit Criteria
- [ ] A developer can open Ripple Browser, point a thread at a local repo, run a coding fix in **Codex** or **Claude Code**, let the agent test `localhost` in a silent `1440x900` Ripple Container, inspect console errors + screenshots in `agent-ui/`, approve a `Final confirm` action, and roll back cleanly if needed.
