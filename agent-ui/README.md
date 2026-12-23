# Agent UI

Browser-native workspace UI (side panel / WebUI / extension) for Ripple Browser.

## First-run onboarding (`chrome://setup`)

The welcome popup lives in `src/onboarding/` (entry `onboarding.html`).

- **Preview:** `npm run dev`, then open http://127.0.0.1:4281/onboarding.html.
  Outside the browser a mock bridge fakes browsers, a timed import and agent
  detection, so every screen can be reviewed without a Chromium build.
- **Ship:** `npm run build:onboarding` writes `onboarding.{html,js,css}` into
  `core/chromium/components/ripple_onboarding/resources/`, which
  `resources.grd` packs into the browser. Re-run it after any change and
  commit the output.
- **Native side:** the popup window is
  `core/chromium/chrome/browser/ripple/onboarding/`; the messages the page
  sends are in `src/onboarding/bridge.ts` and are handled in
  `core/chromium/chrome/browser/ui/webui/onboarding/onboarding_handler.cc`.
