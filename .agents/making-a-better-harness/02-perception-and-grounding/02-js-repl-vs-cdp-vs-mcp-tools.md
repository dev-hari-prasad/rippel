# 02.2 — Why a Playwright-Syntax JS REPL Beats 25+ MCP Tools & Raw CDP

One of the sharpest empirical findings from Aside's engineering blog (*"How we built a browser agent that outperforms Fable"*) directly challenges both **Playwright MCP** and **raw CDP harnesses**.

---

## 1. Three Ways to Expose a Browser to an LLM

### Approach A: Multi-Tool MCP Schemas (Playwright MCP, Cua Driver MCP)
- Exposes 20–30+ separate JSON-schema tools (`browser_navigate`, `browser_click`, `browser_type`, `browser_select`, `browser_hover`, `browser_drag`, ...).
- **Cost:** **13,000–17,000 tokens** in tool schemas + system instructions before turn 1 even begins.
- **Latency:** Every single click, wait, scroll, and extraction requires a full LLM round-trip (`1 action = 1 inference turn`).

### Approach B: Raw CDP in a Python/JS REPL (`browser-use` v3)
- Deletes wrappers and tells the model to send raw CDP commands (`DOM.querySelector`, `Input.dispatchMouseEvent`, `Page.captureScreenshot`).
- **Problem (Aside's critique):** LLMs have relatively sparse pretraining data on raw CDP wire semantics, session target attachment, and frame execution contexts. They burn extra turns and tokens debugging CDP boilerplate.

### Approach C: Thin Playwright-Syntax JS REPL (`Asidewright` + `bash`)
- **Tool count:** **2 tools total** (`repl` + `bash`).
- **System prompt + tool definitions:** **~10K tokens total** (half of Claude Code's 20K).
- **Prompting Playwright:** Zero tutorial needed — *"We just say, 'Playwright is available.'"*
- **Under the hood:** Not real heavyweight Playwright! `Asidewright` implements Playwright's exact API surface (`page.goto`, `page.getByRole`, `page.locator`, `page.screenshot`, `page.evaluate`) as an **opinionated thin wrapper directly over CDP** — no injected E2E test-runner scripts or process overhead.

---

## 2. Why Code-in-REPL Unlocks Capabilities Tool Menus Cannot

1. **Multi-step batching in 1 turn:** Filling a 12-field form, waiting for validation, and extracting a table happens in **one JS script**, not 15 LLM round-trips.
2. **Error recovery without re-snapshotting:** In a `try/catch` block inside the REPL, the agent can check `isVisible()`, retry, or inspect alternative selectors in milliseconds.
3. **API reverse-engineering escape hatch:** When a hostile site throttles UI clicks or buries data in infinite scroll, the coding agent intercepts `page.on('response', ...)` in the REPL, inspects the site's internal JSON API, and calls `fetch()` inside the authenticated page context — looking 100% identical to the site's own frontend!
4. **Media & canvas inspection:** The agent can step through a video frame-by-frame or read computed CSS animations directly via `page.evaluate()`.

---

## 3. How Ripple Browser Should Support Both MCP & REPL

Because Ripple Browser integrates **4 external coding agents** (**Claude Code**, **OpenCode**, **Codex**, **Antigravity**) — all of which already speak **bash**, **JS/TS**, and **MCP**:
- **Primary path for coding agents:** Ship a **`ripplewright` TypeScript/JS SDK + `ripple repl` daemon** (or `ripple exec` CLI) that all 4 agents can call directly from their native `bash`/REPL tool — costing **near-zero MCP schema tokens**!
- **Secondary MCP path (`Browser MCP`):** Keep a ultra-minimal **4–6 tool MCP** (`browser_eval_js`, `browser_snapshot`, `browser_screenshot`, `browser_fill_secret`) for MCP-only clients or strict sandboxed modes where arbitrary bash/JS is disabled.
