# 08.1 — `Ripplewright` API Specification (Playwright-Compatible Agent REPL)

To capture Aside's **~10K-token prompt efficiency** and **high benchmark reliability** across Claude Code, OpenCode, Codex, and Antigravity, `orchestrator/` should expose a persistent TypeScript/JS REPL runtime (**`Ripplewright`**) whose surface matches Playwright's idioms directly over thin CDP.

---

## 1. Core Globals Exposed in the REPL Sandbox

Every REPL turn executes inside an isolated VM/worker context with persistent variables across turns (`const`, `let` stored on session state if desired) and these pre-bound globals:

### Browser & Page (`page`, `context`)
- **Navigation:** `page.goto(url, opts?)`, `page.reload()`, `page.goBack()`, `page.url()`, `page.title()`
- **Snapshots (Aside-style):** `await page.snapshot({ scopeRef?, query?, cursor? })` → returns compact AXTree with `@e1` refs + `iframe` IDs + `focus` states
- **Playwright Locators:** `page.locator(selector)`, `page.getByRole(role, { name })`, `page.getByText(text)`, `page.getByLabel(label)`
- **Ref Shortcuts:** `await page.clickRef('@e14')`, `await page.fillRef('@e7', 'hello')`, `await page.selectRef('@e9', 'value')`
- **Eval & Network:** `await page.evaluate(fn, arg?)`, `await page.waitForResponse(pred)`, `page.getErrors({ tail })`, `page.getRequests(filter)`
- **Visual:** `await page.screenshot({ fullPage?, clip?, som?: true })`

### Security & OS Extensions
- **`vault.fill(ref, credentialId)`:** Blind credential autofill via Touch ID / Keychain (returns `{ status: 'filled' }`, never plaintext).
- **`computer` (`@trycua/cua-driver`):** Optional MIT-licensed desktop fallback (`computer.listApps()`, `computer.getWindowState(pid, wid)`, `computer.click(...)`, `computer.typeText(...)`) for native dialogs, Finder, Xcode, or iOS Simulator.

---

## 2. Automatic Execution Output Contract

Every REPL evaluation returns a compact, deterministic envelope:
```ts
{
  ok: boolean,
  result?: string,        // concise return/console output (offloaded to file if > 4 KB)
  artifactPath?: string,  // path on disk for large outputs
  signals: Signal[],      // [popup, download, dialog, nav, console_error]
  activeTab: { id, url, title }
}
```
Notice how this simultaneously implements **Aside's REPL + Signals**, **Manus's Dual-Form Offloading**, and **SWE-agent's State Footer** in one small payload.
