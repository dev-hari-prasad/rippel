# 03.2 — Real Authenticated Sessions, Anti-Bot Resilience & Ripple Containers

Based on Aside's *"An AI Agent That Doesn't Get Blocked by Bot Detection"* (Nov 6, 2026) and Ripple's vendored **Containers** feature (`core/chromium/brave/browser/containers/`).

---

## 1. Why Cloud Agents Get Blocked While Local Browser Agents Succeed

Cloud browser providers (even with residential proxies) fail on Amazon, Costco, Ikea, TikTok, Reddit, Instagram, and enterprise SaaS because sites evaluate **multi-signal trust**:
1. **IP reputation & ASN:** Datacenter IPs trigger immediate WAF challenges.
2. **Cold cookie jar & zero session history:** Logging in from scratch every run triggers 2FA, email codes, and puzzle CAPTCHAs.
3. **Device & TLS fingerprint mismatch:** Headless Linux containers don't match the user's real macOS desktop history.
4. **Input timing anomalies:** Superhuman instantaneous clicks or missing hover/focus sequences trigger behavioral checks (e.g., sustained mouse hold checks that broke OpenAI's Dot on Ikea).

**Result:** Running locally inside Ripple Browser inherits the user's home IP, real cookies, timezone, and months of browsing history — turning "unknown bot from a datacenter" into "known returning user."

---

## 2. Isolating Parallel Agents With Ripple Containers

Ripple already vendors Brave's **Containers** (`core/chromium/brave/browser/containers/`) and `patches/brave/containers/`. This is a massive head start for Ripple Browser:

- **Default Authenticated Mode:** Agent runs inside the user's main container/profile for tasks needing logged-in work dashboards (GitHub, Linear, Datadog, AWS, Replit).
- **Isolated Container Mode:** For untrusted research, scraping, or multi-account testing, `orchestrator/` spawns tabs inside a dedicated **Ripple Container** (`StoragePartition`) — isolating cookies and storage **without** spawning a separate Chromium binary!
- **Incognito / Clean Mode (Aside's Privacy Pattern):** One toggle runs the task in an incognito context with Vault autofill disabled so the agent cannot touch signed-in accounts.

---

## 3. Graceful Human Handoff for CAPTCHAs, MFA & Final Confirm

Never let an agent loop infinitely when a site throws a hard human gate (one user reported an agent re-opening a CAPTCHA modal 11 times):
1. **Detect & Pause:** When a WebAuthn/passkey prompt, SMS OTP, or unsolvable puzzle CAPTCHA appears, `orchestrator/` emits `session.status = waiting_human` and focuses/surfaces the live tab preview in `agent-ui/`.
2. **Human Clears the Step:** User completes the 2FA/passkey in the real Ripple tab; the session cookies persist natively, and the agent resumes the exact same turn.
3. **Final Confirm Gate:** Like Aside's *Final confirm* toggle, pause and require explicit user approval in `agent-ui/` before any irreversible action (checkout/payment submission, deleting production resources, posting comments, sending emails).
