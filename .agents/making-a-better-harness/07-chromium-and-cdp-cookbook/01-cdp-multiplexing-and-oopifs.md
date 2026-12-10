# 07.1 — CDP Multiplexing, `flatten: true`, and OOPIF Iframes

Modern SaaS dashboards (Stripe Checkout, GitHub SSO, Jira, Replit, Google Auth) embed critical controls inside **Out-of-Process Iframes (OOPIFs)**. Under Chromium's Site Isolation, cross-origin iframes run in separate renderer OS processes — making them invisible to naive `Runtime.evaluate` calls on the top frame.

---

## 1. Flat Session Multiplexing (`Target.setAutoAttach`)

Always initialize CDP target discovery with **flattened mode**:

```json
{
  "method": "Target.setAutoAttach",
  "params": {
    "autoAttach": true,
    "waitForDebuggerOnStart": false,
    "flatten": true,
    "filter": [
      { "type": "page", "exclude": false },
      { "type": "iframe", "exclude": false },
      { "type": "worker", "exclude": true }
    ]
  }
}
```

### What Happens Next
- Whenever a page or cross-origin OOPIF mounts, Chromium emits `Target.attachedToTarget` with a unique `sessionId` and `targetInfo` (`targetId`, `type: "iframe"`, `url`).
- Every subsequent CDP command sent over the **single WebSocket / Unix socket** simply includes `"sessionId": "<child_session>"` to execute directly inside that iframe's renderer process.

---

## 2. Maintaining a Live Frame-to-Session Tree

In `Ripplewright`'s CDP manager:
1. Call `Page.getFrameTree` on the root page `sessionId` to map same-process `frameId`s.
2. Listen to `Target.attachedToTarget` / `Target.detachedFromTarget` and `Page.frameAttached` / `Page.frameDetached` to associate every `frameId` (both same-origin and OOPIF) with its owning `sessionId`.
3. Tag every snapshot element ref with its **frame ID** (e.g., `f0:e12` for main frame, `f2:e4` for Stripe OOPIF) — matching Aside's practice of including `iframe ID` directly in the modified AXTree!

---

## 3. Target Crash & Navigation Recovery

- Listen to `Inspector.targetCrashed` and `Target.targetDestroyed`.
- Never allow a hanging CDP call when a target navigates or crashes mid-flight: wrap every `send(sessionId, method, params)` in an abortable promise linked to `detachedFromTarget` + a per-call timeout (e.g., `10s` default), returning an explicit `target_detached` or `navigation_interrupted` signal instead of hanging the agent loop.
