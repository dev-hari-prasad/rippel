# Making a Better Browser Agent Harness — Deep Engineering Corpus (`35` Documents)

A comprehensive research and architecture knowledge base synthesizing engineering insights from **Aside** (`aside.com`), **Cua Driver** (`cua.ai/cua-driver`, `trycua/cua`), **Pi (`pi-mono`)**, **T3 Code** (`pingdotgg/t3code`), **OpenHands**, **SWE-agent / `mini-swe-agent`**, **OpenCode & `oh-my-opencode`**, **Aider**, **Cline**, **Browser-Use**, **Stagehand**, **Vercel `agent-browser`**, **WebMCP**, **Chrome DevTools MCP**, **Manus**, and **Anthropic**, tailored directly to **Ripple Browser** (`Ripple` + `orchestrator/` + `agent-ui/`).

---

## Executive Verdict on `cua-driver` + Ripple Browser

**Can Ripple Browser build on top of `cua-driver` (`@trycua/cua-driver`)? Yes — as a hybrid foundation, NOT as a raw 25-tool MCP prompt.**
1. **Use `cua-driver` (MIT-licensed Rust + UniFFI runtime)** for cross-platform OS desktop automation (macOS SkyLight/AX, Windows UIA, Linux AT-SPI/X11/Wayland), its action-verification contract (`confirmed` / `unverifiable` / `escalation`), and its background delivery primitives. Avoid the optional `cua-perception` extension unless AGPL-3.0 is acceptable.
2. **Do NOT expose `cua-driver`'s 25+ raw MCP tools directly to the LLM** as your primary browser interface — Cua Driver Bench showed raw MCP tool calling scored **74.4%** (`67/90`) while Aside's Playwright-syntax JS REPL + `Asidewright` scored **97.8%** (`88/90`) and **208x lower cost per pass**.
3. **Wrap `cua-driver` + Ripple's CDP/Blink patches in a thin Playwright-syntax JS REPL (`Ripplewright`)** inside `orchestrator/`, so all four BYOS coding agents (**Claude Code**, **OpenCode**, **Codex**, **Antigravity**) get ~10K-token prompt efficiency, background `1440x900` Ripple tabs, and OS desktop fallback.

---

## Corpus Index (`35` Documents across `8` Chapters)

### `01-foundations/` — Harness Philosophy & Control Planes
- [01-the-bitter-lesson-and-harnesses.md](01-foundations/01-the-bitter-lesson-and-harnesses.md) — Aside vs Browser-Use vs Playwright MCP vs Stagehand vs `agent-browser`
- [02-pi-mono-and-minimal-loops.md](01-foundations/02-pi-mono-and-minimal-loops.md) — `pi-mono/core` loop, JSONL tree sessions, steering queues, and cut-point compaction
- [03-t3code-control-plane-pattern.md](01-foundations/03-t3code-control-plane-pattern.md) — T3 Code BYOS control-plane model, Git worktrees, multi-client sync
- [04-context-engineering-manus-anthropic.md](01-foundations/04-context-engineering-manus-anthropic.md) — Manus KV-cache & dual-form tool results + Anthropic long-horizon initializer/progress handoffs

### `02-perception-and-grounding/` — Seeing & Acting on Web Pages
- [01-ax-trees-and-ref-stabilization.md](02-perception-and-grounding/01-ax-trees-and-ref-stabilization.md) — `Accessibility.getFullAXTree`, Asidewright's 70% snapshot reduction, `semantic_v2`, ref stability
- [02-js-repl-vs-cdp-vs-mcp-tools.md](02-perception-and-grounding/02-js-repl-vs-cdp-vs-mcp-tools.md) — Why 2 tools (Playwright JS REPL + bash) beat 13K–17K-token MCP schemas & raw CDP
- [03-hybrid-som-and-vision-fallback.md](02-perception-and-grounding/03-hybrid-som-and-vision-fallback.md) — Set-of-Mark (SoM), `DOMSnapshot.captureSnapshot`, `1440x900` viewport, CUA visual fallback
- [04-async-signals-and-steering.md](02-perception-and-grounding/04-async-signals-and-steering.md) — Steering messages for popups, downloads, dialogs, and navigation mid-turn

### `03-browser-internals-and-anti-bot/` — Why Owning Ripple Matters
- [01-blink-and-chromium-patches.md](03-browser-internals-and-anti-bot/01-blink-and-chromium-patches.md) — Blink patches for silent background agent tabs, zero focus steal, and `1440x900` offscreen layout
- [02-real-sessions-and-containers.md](03-browser-internals-and-anti-bot/02-real-sessions-and-containers.md) — Real profile anti-bot resilience, CAPTCHA/MFA handoff, and Ripple Containers isolation
- [03-devtools-cdp-and-extension-limits.md](03-browser-internals-and-anti-bot/03-devtools-cdp-and-extension-limits.md) — Why Chrome extensions fail (focus steal, site restrictions) and Chrome `--remote-debugging-port` traps

### `04-cua-driver-deep-dive/` — Evaluating `cua.ai/cua-driver`
- [01-cua-driver-architecture.md](04-cua-driver-deep-dive/01-cua-driver-architecture.md) — Rust core, UniFFI C ABI, macOS SkyLight/AX, Windows UIA, Linux X11/Wayland boundaries
- [02-action-ladder-and-verification.md](04-cua-driver-deep-dive/02-action-ladder-and-verification.md) — Background-first 4-rung ladder, `confirmed` vs `unverifiable`, `escalation`, retry safety
- [03-building-ripple-on-cua-driver.md](04-cua-driver-deep-dive/03-building-ripple-on-cua-driver.md) — Concrete architecture, licensing (MIT vs FSL-1.1-MIT vs AGPL-3.0), and integration blueprint

### `05-security-memory-and-evals/` — Production Hardening & Orchestration
- [01-blind-vault-and-secret-isolation.md](05-security-memory-and-evals/01-blind-vault-and-secret-isolation.md) — Aside Vault pattern: Secure Enclave / TPM / ML-KEM-768, blind `fill_secret`, prompt-injection boundaries
- [02-local-memory-and-skills.md](05-security-memory-and-evals/02-local-memory-and-skills.md) — Markdown local memory, progressive skill loading, routines/monitors, history lookup
- [03-provider-sdks-and-central-layer.md](05-security-memory-and-evals/03-provider-sdks-and-central-layer.md) — Normalizing Claude Agent SDK, OpenCode SDK, Codex SDK/app-server, and Antigravity SDK
- [04-benchmarks-and-eval-harness.md](05-security-memory-and-evals/04-benchmarks-and-eval-harness.md) — Online-Mind2Web, Odyssey, BU-Bench-V1, Cua Driver Bench, and Ripple's internal eval harness

### `06-other-sota-harnesses/` — Lessons From Adjacent Agent Architectures
- [01-openhands-eventstream-and-sandbox.md](06-other-sota-harnesses/01-openhands-eventstream-and-sandbox.md) — EventStream (`ActionEvent` / `ObservationEvent`) and persistent Action Execution Servers
- [02-swe-agent-and-aci-design.md](06-other-sota-harnesses/02-swe-agent-and-aci-design.md) — Agent-Computer Interface (ACI), windowed outputs, pre-execution linting, `mini-swe-agent`
- [03-opencode-and-oh-my-opencode.md](06-other-sota-harnesses/03-opencode-and-oh-my-opencode.md) — OpenCode LSP/MCP registry + `oh-my-opencode` lifecycle hooks and async subagents
- [04-aider-repomap-and-cline-checkpoints.md](06-other-sota-harnesses/04-aider-repomap-and-cline-checkpoints.md) — Tree-sitter + PageRank repo map, `SEARCH/REPLACE` diffs, Cline shadow-Git checkpoints
- [05-webmcp-vs-chrome-devtools-mcp.md](06-other-sota-harnesses/05-webmcp-vs-chrome-devtools-mcp.md) — W3C `navigator.modelContext` (WebMCP) vs `chrome-devtools-mcp`
- [06-comet-atlas-and-dia-postmortem.md](06-other-sota-harnesses/06-comet-atlas-and-dia-postmortem.md) — Why Perplexity Comet, ChatGPT Atlas, and Dia struggled — and how Ripple avoids their traps

### `07-chromium-and-cdp-cookbook/` — Low-Level Browser Engineering Recipes
- [01-cdp-multiplexing-and-oopifs.md](07-chromium-and-cdp-cookbook/01-cdp-multiplexing-and-oopifs.md) — `Target.setAutoAttach({ flatten: true })`, `sessionId` routing across OOPIFs, crash recovery
- [02-axtree-and-domsnapshot-recipes.md](07-chromium-and-cdp-cookbook/02-axtree-and-domsnapshot-recipes.md) — Pruning `Accessibility.getFullAXTree`, stitching iframes, `DOMSnapshot` occlusion checks
- [03-trusted-input-dialogs-and-files.md](07-chromium-and-cdp-cookbook/03-trusted-input-dialogs-and-files.md) — `Input.*` trusted events, `Page.setInterceptFileChooserDialog`, dialog deadlock guards, downloads
- [04-network-console-and-api-replay.md](07-chromium-and-cdp-cookbook/04-network-console-and-api-replay.md) — Bounded console/network ring buffers, header redaction, in-page API reverse-engineering
- [05-ripple-ui-and-sidepanel-wiring.md](07-chromium-and-cdp-cookbook/05-ripple-ui-and-sidepanel-wiring.md) — Mapping Ripple Browser C++ hooks onto `core/patches/ripple/ui/` and `containers/`

### `08-orchestrator-engineering/` — Ripple Browser Implementation Blueprints
- [01-ripplewright-api-specification.md](08-orchestrator-engineering/01-ripplewright-api-specification.md) — Exact `Ripplewright` JS REPL API (`page`, `snapshot`, `vault`, `computer`, `signals`)
- [02-sandboxing-worktrees-and-permissions.md](08-orchestrator-engineering/02-sandboxing-worktrees-and-permissions.md) — Worktree isolation, macOS `sandbox-exec`, Ripple Containers, 4-tier risk gates
- [03-token-budgeting-and-model-routing.md](08-orchestrator-engineering/03-token-budgeting-and-model-routing.md) — 10K prompt cap, KV-cache prefix stability, snapshot pruning, tiered routing
- [04-multi-agent-concurrency-and-locks.md](08-orchestrator-engineering/04-multi-agent-concurrency-and-locks.md) — Preventing Git locks, port `:3000` collisions, cookie leaks, and focus fights
- [05-ambient-routines-and-external-triggers.md](08-orchestrator-engineering/05-ambient-routines-and-external-triggers.md) — Scheduled rollout/CI monitors, webhook triggers, and Slack/Discord remote steering
