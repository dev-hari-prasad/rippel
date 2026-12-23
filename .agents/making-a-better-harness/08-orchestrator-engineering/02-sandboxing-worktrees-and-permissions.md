# 08.2 — Sandboxing, Worktrees, and Permission Risk Tiers

Because Ripple Browser runs **locally** with access to both the user's filesystem (via Claude Code / Codex / OpenCode / Antigravity) and the user's authenticated browser sessions, defense-in-depth is mandatory.

---

## 1. Three-Layer Isolation Model

1. **Filesystem Isolation (`git worktree`):**
   - Coding tasks never mutate `main` directly; `Session Router` binds each thread to `.ripple/worktrees/<thread-id>` on a dedicated branch.
   - Shadow-Git checkpoints capture pre-turn state for instant 1-click rollback.
2. **Process & Command Sandboxing:**
   - Leverage each provider's native sandbox (`claude` permissions, `codex` sandbox, `google-antigravity` `LocalAgentConfig` read-only default) and optionally wrap untrusted REPL/bash helpers on macOS with `sandbox-exec` (Seatbelt profile allowing reads in repo + writes only in worktree + `~/.ripple/artifacts/`).
3. **Browser Session Isolation (Ripple Containers + Incognito):**
   - **Trusted Work Container:** Signed-in GitHub, Linear, Datadog, localhost.
   - **Untrusted Research Container / Incognito:** Ephemeral `StoragePartition` with **Vault disabled**, blocking access to personal cookies or banking/shopping accounts during open-web scraping.

---

## 2. Risk-Tiered Approval Gates (`Final confirm`)

Mirror `cua-driver`'s `AuthorizationHost` + Aside's *Final confirm*:

| Risk Tier | Examples | Default Policy |
| :--- | :--- | :--- |
| **Tier 0 (Read-Only)** | `snapshot`, `screenshot`, `getErrors`, `git status` | Auto-allowed |
| **Tier 1 (Reversible Local)** | Edit file in worktree, run unit tests, navigate in agent container | Auto-allowed in workspace |
| **Tier 2 (Sensitive Auth / Local System)** | `vault.fill` on new domain, `computer.*` OS clicks outside Ripple Browser, `npm install` | Per-session or Touch ID prompt |
| **Tier 3 (Irreversible / External Side-Effect)** | Payment/checkout submit, `git push --force`, delete prod resource, post PR comment / tweet / email | **Always pauses** for explicit 1-click **Approve / Deny** in `agent-ui/` (`tool.approval_required`) |
