# 01.1 — The Bitter Lesson & Modern Browser Harness Paradigms

## The Core Debate in 2026 Browser Agents

Across **Aside**, **Browser-Use**, **Playwright MCP**, **Stagehand**, and **Vercel `agent-browser`**, teams converged on the same lesson: **model capability sets the ceiling, but the harness determines how close you get to that ceiling — and at what token cost.**

Where they sharply disagree is **what abstraction the LLM should see**.

| Harness | Core Interface Shown to LLM | Token Overhead (System + Schema) | Strength | Weakness |
| :--- | :--- | :--- | :--- | :--- |
| **Playwright MCP** (Microsoft) | 20–30+ structured MCP tools (`browser_click`, `browser_type`, etc.) | **~13K–17K tokens** upfront just for tool schemas | Clean MCP isolation; strict tool boundaries | Bloated schemas; rigid menu breaks on novel widgets; scored **84.0%** on Online-Mind2Web (vs Aside **99.0%**) |
| **Browser-Use (Raw CDP)** | Persistent Python REPL + raw CDP commands | Low schema overhead | Unconstrained programmatic escape hatch ("Bitter Lesson": delete wrappers) | LLMs have far less pretraining on raw CDP (`DOM.getBoxModel`, `Runtime.evaluate`) than Playwright; wastes tokens debugging CDP quirks |
| **Stagehand** (Browserbase) | 4 SDK primitives (`act`, `observe`, `extract`, `agent`) | Moderate (SDK-managed) | Self-healing selectors, Zod extraction, server-side caching | Best suited for deterministic app scripts/scrapers rather than general open-ended user errands |
| **Vercel `agent-browser`** | Native Rust CLI + Node daemon + `snapshot -i` (`@e1`) | Very low (**~93% reduction** vs Playwright MCP) | Sub-millisecond Rust CLI; bypasses MCP schema bloat | Shell-command granularity only (no stateful JS variables/loops inside a single browser evaluation turn) |
| **Aside (`Asidewright`)** | **2 core tools**: JS REPL (100% Playwright syntax) + `bash` | **~10K tokens total** (system + tools) | Matches model training distribution (Playwright JS) while compiling directly to thin CDP underneath; **99.0%** Online-Mind2Web, **93.0%** BU-Bench-V1, **97.8%** Cua Driver Bench | Proprietary closed-source browser |

---

## Aside's 4 Core Harness Principles (Jun Kim, June 2026)

1. **Follow the model's training data distribution:**
   - LLMs have seen orders of magnitude more **Playwright TypeScript/JS** code than raw Chrome DevTools Protocol calls or bespoke browser MCP tool names.
   - Instead of inventing new tool verbs or teaching Playwright in the prompt, Aside simply states *"Playwright is available"* and provides an API (`Asidewright`) whose surface is **100% identical to Playwright** while compiling directly to thin CDP calls (eliminating Playwright's E2E test-runner bloat).
2. **Minimal instructions = higher intelligence:**
   - Hallucinations stem from conflicting rules and noisy state descriptions.
   - Aside keeps its entire system prompt + tool definitions under **10K tokens** (half of Claude Code's ~20K).
   - **Never let AI auto-tune prompts on benchmarks ("benchmaxxing"):** auto-generated rules (`"When X, do Y"`, `"Never do A, B, C"`) pile conflicting instructions onto the model and degrade generalization.
3. **Protect the context window aggressively:**
   - Raw HTML/DOM is ~90% `<div>` and CSS noise. Aside uses a heuristically pruned accessibility tree with virtual refs that cut snapshot size by **70%** compared to `agent-browser` on `aside.com/sota` and **80%** fewer tokens overall.
4. **Stand on the shoulders of giants:**
   - Aside started from `pi-mono/core` and explicitly borrowed ideas from **Codex**, **Claude Code**, **OpenCode**, and `oh-my-opencode`.

---

## Key Architectural Takeaway for Ripple Browser

Ripple Browser shouldn't copy Playwright MCP's 30-tool bloat *or* force LLMs to hand-write raw CDP JSON packets. Build **`Ripplewright`**: a thin, Playwright-compatible JS REPL + compact snapshot layer backed by Chromium CDP (and optionally `cua-driver` for OS fallback).
