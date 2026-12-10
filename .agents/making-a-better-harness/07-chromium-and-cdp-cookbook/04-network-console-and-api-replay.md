# 07.4 — Network/Console Ring Buffers & API Reverse-Engineering

Two of Aside's highest-leverage developer capabilities (*Aside for Developers*, *How we built a browser agent that outperforms Fable*):
1. **Triaging bugs/CI directly from live browser console & network telemetry.**
2. **Reverse-engineering internal site APIs** when UI automation is slow or hostile.

---

## 1. Zero-Bloat Telemetry Ring Buffers

Never stream every `Network.requestWillBeSent` and `console.log` straight into the LLM context window — that burns thousands of tokens on analytics beacons and React dev warnings.

Instead, maintain a **bounded in-memory ring buffer per tab** inside `Ripplewright` (e.g., last 200 requests, last 100 console/exception entries):
- Subscribe to:
  - `Runtime.consoleAPICalled` (especially `type: "error" | "assert"`)
  - `Runtime.exceptionThrown` (uncaught exceptions + stack trace URL/line)
  - `Network.requestWillBeSent`, `Network.responseReceived`, `Network.loadingFailed`
- Expose compact query methods in the REPL:
  - `page.getErrors({ tail: 20 })` — uncaught exceptions + `status >= 400` responses
  - `page.getRequests({ urlIncludes: "/api/", method: "POST" })`
  - `page.getResponseBody(requestId)` — fetches `Network.getResponseBody` on demand (saved to artifact file if `> 4 KB`)

---

## 2. Redaction Boundary (Security Non-Negotiable)

Before any network entry reaches the LLM or artifact logs:
- **Strip sensitive headers by default:** `Authorization`, `Cookie`, `Set-Cookie`, `X-Api-Key`, `X-CSRF-Token`.
- Only allow header inspection on `localhost` / explicitly user-approved dev origins.

---

## 3. Enabling the "API Reverse-Engineering" Superpower

In Aside's Fable post, Jun Kim noted that giving a coding agent a Playwright JS REPL enabled a remarkable emergent behavior: when a page's UI resisted clicks, the agent inspected `Network` responses, discovered the underlying REST/GraphQL endpoint, and called `fetch()` inside the page context (inheriting real cookies + CSRF state).
- **`Ripplewright` makes this ergonomic** by providing `page.waitForResponse(predicate)` and `page.evaluate(async () => fetch(...))` right inside the JS REPL.
