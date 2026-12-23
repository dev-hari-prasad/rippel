# Ripple Browser — Implementation Plans

Ordered build roadmap for Ripple Browser, grounded in the 35-document research corpus in [`.agents/making-a-better-harness/`](file:///Users/santa24/Ripple%20Browser/.agents/making-a-better-harness/README.md).

---

## Build Order (Dependencies First)

| Phase | Plan | What It Unlocks | Hard Dependencies |
| :--- | :--- | :--- | :--- |
| **Phase 1** | [01-ripple-chromium-foundation.md](01-ripple-chromium-foundation.md) | Forked Helium binary built in CI, authenticated local CDP bridge, silent `1440x900` agent tabs, Containers, SidePanel host | Monorepo (`core/` + `platforms/macos/` + `.github/`) |
| **Phase 2** | [02-create-common-harness.md](02-create-common-harness.md) | `orchestrator/` daemon + `Ripplewright` Playwright-syntax REPL + unified `ProviderAdapter` for **Claude Code, OpenCode, Codex, Antigravity** + optional `@trycua/cua-driver` OS fallback | Phase 1 `RippleLocalBridge` (or temp dev CDP endpoint during Phase 1) |
| **Phase 3** | [03-vault-for-secrets.md](03-vault-for-secrets.md) | Hardware-backed **Vault** (`Touch ID` / Secure Enclave) + blind `vault.fill()` + snapshot/network secret redaction | Phase 2 `Ripplewright` + `Final confirm` approval bus |
| **Phase 4** | [04-agent-ui-and-essential-ux.md](04-agent-ui-and-essential-ux.md) | `agent-ui/` side panel, provider switcher, MFA/CAPTCHA handoff, `Final confirm` cards, turn diffs/rollback, local Markdown memory/skills, eval fixtures | Phases 1–3 |
| **Phase 5** | [05-ripple-ui-kit.md](05-ripple-ui-kit.md) | Native-first UI rule, shared design tokens, `chrome/browser/ripple/ui/` kit, thinner UI patch | Sidebar + NTP (in progress) |
| **Phase 6** | [06-ripple-shield.md](06-ripple-shield.md) | uBlock Origin rebranded as Ripple Shield: overlay-only rebrand + CSS UI refresh, pristine upstream, one-line version bumps | Phase 5 tokens |

---

## Fast Parallel Development Strategy (Zero Local Chromium Rebuild Bottleneck)

Because local Chromium builds need ~100+ GB disk space, run two tracks in parallel:
- **Track A (CI — `platforms/macos/` + `.github/workflows/`):** Land Chromium C++ patches (`RippleLocalBridge`, `RippleBackgroundTabGuard`, `1440x900` viewport) in `core/` and let GitHub Actions / Blacksmith compile `.dmg` releases.
- **Track B (Local — `orchestrator/` + `agent-ui/` + `vault/`):** Develop the entire Node/TypeScript central harness, `Ripplewright`, Vault, and React UI **locally** against a prebuilt Ripple `.app` (or Chromium dev build with `--remote-debugging-pipe`), iterating in milliseconds with hot-reload.
