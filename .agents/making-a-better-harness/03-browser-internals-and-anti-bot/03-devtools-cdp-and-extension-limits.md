# 03.3 — Why Chrome Extensions & Stock `--remote-debugging-port` Fail

Understanding why both **Chrome extensions** (like *Claude in Chrome*) and **external Playwright/CDP attachers** hit walls explains why Ripple Browser is building a **forked Chromium (Helium)** rather than a Chrome extension.

---

## 1. Limitations of Chrome Extensions (Observed in Aside vs. Claude in Chrome)

1. **Extension API Sandboxing & Site Blocks:**
   - Chrome extensions rely on `chrome.debugger`, `chrome.tabs`, and `chrome.scripting` permissions, which exhibit site-specific gaps, permission popups, and content-script CSP/isolated-world limitations (e.g., documented failures on Instagram/Reddit/Coupang even after user site approval).
   - Every time an extension attaches `chrome.debugger` to a tab, Chrome shows the notorious **"Started debugging this browser"** infobar banner across the viewport, shifting layout height and breaking visual coordinates!
2. **Focus Stealing:**
   - Extensions cannot patch Blink to keep agent tabs rendering silently in the background at `1440x900` without activating windows or disrupting user focus.
3. **Vendor Lock-In:**
   - *Claude in Chrome* locks you to Anthropic models and Anthropic's extension policy rules (prohibiting signups, purchases, etc.). Ripple Browser decouples the browser from any single AI vendor.

---

## 2. The Stock Chrome `--remote-debugging-port` Trap (Documented in Cua Driver)

As `cua-driver`'s browser docs explicitly warn:
- **Modern Chrome/Edge ignore `--remote-debugging-port` on the default `user-data-dir`** (security hardening introduced in Chrome 136+): no listener opens and no `DevToolsActivePort` file is written.
- Passing a custom `--user-data-dir` creates a **brand-new signed-out profile** (losing all user cookies, logins, and anti-bot trust!).
- Enabling remote debugging via UI/policy exposes an **unauthenticated loopback WebSocket** where any local process running as the same OS user can read all cookies and storage.

---

## 3. How Ripple Browser Solves This Properly

Because Ripple Browser owns **Helium (`core/`)**:
1. **No yellow "debugging this browser" infobar:** Attach internal `DevToolsAgentHost` / CDP sessions cleanly in C++ without the external debugger banner.
2. **Authenticated local bridge instead of wide-open loopback port:** Expose CDP/bridge control over an **authenticated Unix domain socket / per-session token** (or named pipe) owned exclusively by `orchestrator/`, preventing arbitrary local scripts from hijacking browser cookies.
3. **Full access to user sessions + Helium Containers:** Works seamlessly on signed-in profiles *or* isolated containers without CLI restart hacks.
