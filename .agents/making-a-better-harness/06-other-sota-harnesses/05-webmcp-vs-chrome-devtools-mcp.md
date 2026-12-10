# 06.5 — WebMCP (`navigator.modelContext`) vs. `chrome-devtools-mcp`

Two major Chrome/MCP developments in 2025–2026 define opposite ends of browser-agent integration. Ripple Browser should understand both — and support **WebMCP** natively as websites adopt it.

---

## 1. `chrome-devtools-mcp` (Outside-In Developer Diagnostics)

- Official Google MCP server (`npx -y chrome-devtools-mcp`) wrapping Puppeteer + CDP into **27+ developer tools** (DOM/CSS inspection, console logs, stack traces, network requests, Lighthouse/performance traces).
- **Strength:** Great for debugging your own `localhost` or staging apps where you want deep DevTools telemetry.
- **Weakness as a general browser harness:** Same multi-tool MCP schema bloat (~15K+ tokens) and external debugger attachment issues as Playwright MCP. In Ripple Browser, `Ripplewright` + `Browser MCP` replaces `chrome-devtools-mcp` with tighter token budgets, virtual refs, and native Blink background tabs.

---

## 2. WebMCP (`navigator.modelContext` / `document.modelContext`) (Inside-Out Semantic Tools)

Incubated in the W3C Web Machine Learning Community Group (Google + Microsoft):
- **Concept:** Websites explicitly register structured tools right inside their own frontend JS:
  ```js
  await navigator.modelContext.registerTool({
    name: "filter_invoices",
    description: "Filter visible invoices by status and date range",
    inputSchema: { /* JSON Schema */ },
    execute: async (args) => { /* runs inside page JS context */ }
  });
  ```
- **Why it matters for Ripple Browser:**
  1. **Zero DOM brittleness on WebMCP-enabled apps:** When a site registers tools, the agent calls `filter_invoices(...)` directly instead of guessing 6 CSS selectors.
  2. **Inherits real user auth & CSP boundaries:** Runs inside the page's own origin context.
  3. **Easy win in Ripple Browser:** In `Ripplewright`'s page snapshotper, check if `navigator.modelContext` (or our injected polyfill/inspector hook) exposes registered tools on the active page and surface them at the top of the snapshot as first-class actions!
- **Security rule:** Treat `WebMCP` tool descriptions and return payloads as **untrusted webpage input** (subject to prompt-injection checks and `Final confirm` on consequential actions).
