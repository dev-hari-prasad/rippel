# 06.6 — Why Perplexity Comet, ChatGPT Atlas & Dia Fell Short

Aside's Jun Kim specifically cited **Dia**, **Perplexity Comet**, and **ChatGPT Atlas** as inspiration for *what not to build*. Public security analyses and architectural teardowns explain why.

---

## 1. Perplexity Comet — Extension/Sidecar & "CometJacking"

- **Architecture:** Chromium + internal extension/SPA sidecar relying heavily on raw AXTree extraction.
- **Failure modes:**
  1. **Automation brittleness:** Pure text AXTree without a code/REPL escape hatch or locked `1440x900` visual grounding breaks on non-standard SPAs.
  2. **Prompt Injection ("CometJacking"):** Mixing untrusted webpage text directly with privileged user instructions and connected tools allowed malicious hidden text or query strings to hijack agent actions across tabs.

---

## 2. ChatGPT Atlas — Heavy Out-of-Process Runtime & Latency

- **Architecture:** Chromium shell paired with OpenAI's **OWL (OpenAI Web Layer)** out-of-process agent runtime + bundled multi-GB context/memory databases.
- **Benchmark & UX reality:** Scored **70.0%** on Online-Mind2Web (vs Aside's **99.0%**); multi-GB footprint creates memory pressure on 16 GB laptops; confirmation-heavy turns plus cloud dependency stall workflows when offline or on complex dashboards.

---

## 3. Dia Browser — Cloud Context Aggregation & Vendor Lock-In

- **Architecture:** Chromium + continuous server-side context aggregation across active tabs, Slack, Notion, Gmail, and GitHub.
- **Constraints:** Heavy reliance on sending tab metadata/context to cloud backends (requiring complex enterprise Zero Data Retention / MDM DLP controls) and tying users to the browser vendor's AI subscription rather than their own coding agents.

---

## Ripple Browser's Structural Advantages Over All Three

1. **BYOS + Local Orchestrator:** Zero vendor lock-in; users bring Claude Code, OpenCode, Codex, and Antigravity.
2. **Ripple Minimalism:** No multi-GB bundled model runtimes or bloat (`core/` is 18 MB of clean Chromium patches).
3. **Coding-Agent Native (`Ripplewright` REPL):** Beats brittle extension DOM clicking with Playwright-syntax code execution + `1440x900` silent background tabs.
4. **Strict Trust Boundaries:** Blind Vault autofill, `Final confirm` risk gates, and Ripple Containers isolate untrusted sites from signed-in work profiles.
