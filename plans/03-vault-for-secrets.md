# Plan 03 — Vault for Secrets (Blind Credential Autofill & Secret Isolation)

**Goal:** Build a local-first, hardware-backed **Vault** (`orchestrator/src/vault/` + macOS Keychain/Secure Enclave helper) so agents can log into dashboards, staging portals, and developer consoles **without plaintext secrets ever entering LLM prompts, tool outputs, or logs**.

Reference architecture: [05.1 — Blind Vault & Secret Isolation](file:///Users/santa24/Ripple%20Browser/.agents/making-a-better-harness/05-security-memory-and-evals/01-blind-vault-and-secret-isolation.md).

---

## 1. Chromium Native PasswordStore Backend & Blink Policy Layer
- [x] **Restore Chromium Password Manager in `core/`:** Unapply `ripple/core/disable-password-manager.patch` and `ripple/ui/remove-autofill-link-to-password-manager.patch` in `core/patches/series` so Chromium's native `PasswordStoreInterface` (`Login Data` + macOS Keychain `OSRipplept` + Passkeys) handles all secret storage.
- [x] **Blink Stores Zero Secrets (`~/.ripple/blink-policies.json`):** Blink acts strictly as a **UI layer + agent protection layer**, storing only per-credential agent access policies (`always_allow`, `ask_every_time`, `never`) while delegating credential storage/decryption to Chromium's native store.
- [ ] **Supported Item Types:**
  - `login` (origin/URL patterns, username, password, TOTP secret)
  - `card` (cardholder, number, expiry, CVV — always gated by `Final confirm`)
  - `identity` (name, email, phone, address)
  - `env_secret` (optional local API tokens scoped to worktree `.env` injection, never echoed to LLM)

---

## 2. Per-Domain Access Policy & Biometric Unlock
- [ ] **Unlock Modes:** Touch ID / OS password unlock with configurable session TTL.
- [ ] **Per-Item / Per-Domain Policies:**
  - `always_allow` (trusted dev/staging logins while Vault unlocked)
  - `ask_every_time` (biometric / UI approval per fill)
  - `never` (banking, crypto, primary email — excluded from agent access completely)
- [ ] **Incognito Rule:** Vault is **hard-disabled** in Incognito / untrusted research containers.

---

## 3. Blind Autofill & Password Generation (`vault.*` in `Ripplewright`)
- [ ] **`vault.listForOrigin(origin)`:** Returns **metadata only** (`[{ id, label, usernameHint, type }]`) — never passwords or card numbers — and only for the active tab's exact origin.
- [ ] **`vault.fill(ref, itemId)`:**
  1. Re-verify `activeTab.origin === item.allowedOrigin` immediately before injection (blocks mid-flight redirect theft!).
  2. Enforce item policy (`ask_every_time` -> emit `tool.approval_required` / Touch ID).
  3. Inject value directly into the DOM node via CDP (`Input.insertText` / native value setter + `input`/`change` events) inside the target `sessionId`.
  4. Return `{ ok: true, filledFields: ['username', 'password'] }` — **never the characters**.
- [ ] **`vault.generateAndFillPassword(passwordRef, confirmRef?)`:** Generates a site-compliant strong password, fills both fields blindly, and prompts the user to save the new credential upon signup success.

---

## 4. Anti-Exfiltration & Prompt-Injection Redaction
- [ ] **Snapshot Redaction:** `page.snapshot()` must replace `<input type="password">` values with `"••••••"` and omit sensitive `value` attributes on secret inputs.
- [ ] **Network & Screenshot Guard:**
  - Strip `Authorization`, `Cookie`, `Set-Cookie`, and `X-Api-Key` headers from `page.getRequests()` by default.
  - Warn/redact if an input's `type` was toggled from `password` to `text` right after `vault.fill()`.

---

## Exit Criteria
- [ ] Agent can sign into a test login portal using `vault.fill()`, trigger a 2FA/TOTP or Touch ID step, and **zero secret characters appear anywhere in JSONL logs, LLM prompts, or snapshots**.
