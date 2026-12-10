# 02.3 — Hybrid Set-of-Mark (SoM), `DOMSnapshot`, and Vision Fallback

Even the best accessibility tree breaks on `<canvas>` apps, Figma/DaVinci-style WebGL tools, custom SVG charts, CAPTCHA widgets, or poorly structured legacy portals. Production harnesses need a **seamless visual fallback**.

---

## 1. The Hybrid Perception Stack

```text
1. Fast Path (85% of turns): Pruned AXTree + Virtual Refs (@e1, @e2)
       │
       ▼ (if target missing, visual check needed, or canvas/iframe opaque)
2. Hybrid Grounding: DOMSnapshot.captureSnapshot bounding boxes + Set-of-Mark (SoM) overlay
       │
       ▼ (if DOM completely opaque — e.g. WebGL / native OS dialog / CAPTCHA)
3. Pure Vision / CUA Mode: 1440x900 screenshot + coordinate click(x, y) / cua-driver OS fallback
```

---

## 2. Set-of-Mark (SoM) Done Right

- Compute visible bounding boxes via `DOMSnapshot.captureSnapshot` (which captures DOM + layout tree + computed styles in one atomic call) or `DOM.getBoxModel`.
- Filter out off-screen, `opacity: 0`, `pointer-events: none`, and occluded elements (verify hit-test center point via `DOM.getNodeForLocation`).
- Draw crisp, high-contrast numbered badges (`[1]`, `[2]`, ...) onto an **ephemeral copy of the screenshot** (never mutating the real webpage DOM, which avoids triggering MutationObservers or anti-bot DOM integrity checks!).
- Map badge `[N]` directly to the same ref ID used in the text AXTree so text and vision agree on element identity.

---

## 3. The `1440x900` Virtual Viewport Trick (Aside's Key Insight)

In *"How we built a browser agent that outperforms Fable"*, Aside revealed a subtle Blink patch that dramatically improved visual/CUA reliability:
- **The Problem:** If an agent shares the user's resizable desktop browser window, every window resize shifts responsive breakpoints, wraps buttons, and breaks pixel coordinates mid-task.
- **The Solution:** Patch Blink so **background agent tabs always lay out and render at a locked `1440x900` virtual viewport**, completely independent of the user's physical window size.
- **Bonus:** Most Computer Use (CUA) vision models were trained heavily around `~1440x900` / `1280x800` desktop viewports, so grounding accuracy jumps noticeably.

---

## 4. Visual Verification Loop

Never mark a UI-mutating step complete without verification:
- Support **targeted element / region zoom screenshots** (as Cua Driver's `zoom` tool does) instead of sending full-resolution 4K desktop images.
- Downscale screenshots cleanly (or cap `max_image_dimension` around `1440px`) and allow `include_screenshot: false` on routine text-ref clicks to save 1,000+ image tokens per turn.
