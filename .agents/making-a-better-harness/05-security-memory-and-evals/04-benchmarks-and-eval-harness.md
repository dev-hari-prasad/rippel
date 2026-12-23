# 05.4 — Benchmarks & Building Ripple Browser's Eval Harness

Aside repeatedly emphasized that they spent **more time verifying benchmark runs than running them**, and used benchmarks to catch harness regressions — while strictly forbidding AI-generated "benchmaxxing" prompt rules.

---

## 1. The 4 Standard Benchmarks to Track

| Benchmark | Scope & Size | What It Actually Tests | Reference SOTA (2026) |
| :--- | :--- | :--- | :--- |
| **Online-Mind2Web** | 300 tasks across 136 live websites | Real-world consumer & SaaS web flows | Aside + GPT 5.5: **99.0%**, GPT-5.4 CUA: **92.8%**, Opus 4.8 + Playwright MCP: **84.0%**, Atlas: **70.0%** |
| **Odyssey** (CMU) | 200 multi-site tasks from real histories | Long-horizon synthesis, memory, multi-tab state (e.g., 30-MLB-stadium trip) | Aside #1 (June 2026) |
| **BU-Bench-V1** (Browser Use) | 100 hard tasks (WebBench, Mind2Web 2, GAIA, BrowseComp) | Adversarial SPAs, deep reasoning, hard web extraction | Aside + GPT 5.5: **93.0%**, Fable 5 + Playwright MCP: **80%**, Fable 5 + Browser Use OSS: **80%** |
| **Cua Driver Bench** (Scale / `AgentEnv`) | 90 macOS trials (10 foreground × 5 + 8 background × 5) | Native app + browser GUI tasks **without disturbing a simulated typing user** | Aside Computer Use + Opus 5.5: **97.8%** (`88/90`), Cua Driver: **74.4%** (`67/90`), Codex CU: **51.1%**, agent-desktop: **47.8%** |

---

## 2. How to Build Ripple Browser's Internal Eval Harness

Don't guess whether a snapshot change, Blink patch, or adapter tweak helped — measure it continuously:

1. **Deterministic Local Fixture Suite (Fast, Free, CI-runnable):**
   - Host 15–20 local HTML/React fixtures (Shadow DOM forms, nested cross-origin iframes, virtualized tables, `alert()`/`confirm()` dialogs, file uploads/downloads, delayed AJAX modals, `<canvas>` click targets).
   - Run against **Ripplewright + Ripple** on every harness PR, checking:
     - **Pass rate**
     - **Median turns to completion**
     - **Total input/output tokens per pass** (catch snapshot bloat immediately!)
     - **Focus-steal check** (assert foreground app/tab focus never changed during background trials!)
2. **Trace Replay & Trajectory Inspection:**
   - Because `orchestrator/` stores every session as append-only JSONL + periodic screenshots, build a simple trace viewer showing every `(snapshot_tokens, repl_code, cdp_signals, effect)` per turn.
3. **Never Benchmaxx Prompts:**
   - Follow Aside's rule: fix failures by improving **snapshot signal-to-noise**, **ref stability**, **steering signals**, and **Blink viewport/focus behavior** — never by appending brittle `"if site is X, click Y"` prompt hacks.
