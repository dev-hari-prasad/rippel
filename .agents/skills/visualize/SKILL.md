---
name: visualize
description: Visualize a problem, solution, architecture, data flow, bug, or decision as a single minimal HTML canvas page (Inter, dot-grid canvas, Phosphor icons, animated data-flow edges). Use when the user types /visualize or asks to visualize / diagram / draw / explain-visually anything.
---

# /visualize

Output is ALWAYS one self-contained `.html` file. Never markdown, never ASCII diagrams, never prose walls.

## Workflow
1. Understand the thing. Read code/logs if needed. Decide the ONE message the viewer must get.
2. `cp ~/.claude/skills/visualize/template.html <cwd>/viz/<kebab-slug>.html` (mkdir `viz/` if missing).
3. Edit ONLY the blocks marked `EDIT` in the copy: title, tldr, nodes, `EDGES`, notes. Do not touch the CSS/JS engine unless a feature is truly missing.
4. Show it: `SendUserFile` with `display: "render"` if available, else `open <file>`.
5. Chat reply: file path + one line. Nothing else.

## Content rules (hard)
- Title: ≤ 8 words. States the thing, not "Overview of…".
- TL;DR: ONE sentence, ≤ 25 words. The answer / root cause / fix.
- Diagram: only nodes required to convey the message. Target 3–8 nodes, max 12. If more, you are over-explaining — cut.
- Node label ≤ 3 words. Optional `.sub` line ≤ 5 words (a value, a file, a number — not a description).
- Edge label ≤ 3 words or none.
- Notes: max 3, each one line ≤ 14 words, each must be actionable or a fact needed to act. Delete any note that restates the diagram.
- Problem vs solution: use two canvases (`Before` / `After`) stacked, same node positions, so the diff is visual.
- Banned: intros, conclusions, "Key takeaways", "Overview", emojis, filler adjectives, restating the question, generic best-practices, anything the user didn't need to act.
- Real names only (actual file paths, table names, endpoints, numbers). No placeholders.

## Typography — Inter, Framer-style (already in template, do not re-decide)
- Source: `https://rsms.me/inter/inter.css` → family `InterVariable, Inter, system-ui, sans-serif`.
- Features: `font-feature-settings: 'cv01','cv09','cv11','ss03','calt'` (single-storey a off, open digits, flat-top 3 etc. — Framer look). Numbers: `font-variant-numeric: tabular-nums`.
- `-webkit-font-smoothing: antialiased`.
- H1: 28px / 600 / line-height 1.1 / letter-spacing -0.035em / `font-variation-settings:'opsz' 32` (Display cut).
- TL;DR: 15px / 400 / lh 1.5 / -0.011em / muted color / max 64ch.
- Node label: 13px / 550 / -0.01em. Node sub: 11.5px / 450 / muted.
- Edge label & meta: 11px / 500 / sentence case (never uppercase) / muted.
- Never use another font. Never bold body text for emphasis — use `<b>` (550) sparingly or the accent color.

## Canvas style — tldraw / eraser.io
- Dot grid bg (20px, 1px dots), 1px hairline border, 14px radius container.
- Nodes: white card, 1px `--line` border, 10px radius, 2-layer soft shadow, icon left + label. Absolutely positioned via `style="left:Xpx;top:Ypx"` on a ~960px wide canvas; set canvas `height`.
- Groups/zones: `.zone` dashed-border labelled rectangle behind nodes (e.g. "Client", "Server", "3rd party").
- Layout: left→right for flows, top→bottom for hierarchies. Align on a 20px grid. Leave whitespace; don't fill the canvas.
- Palette: monochrome zinc + ONE accent (`--accent` blue) for the flow. `--bad` red only on the failing node/edge, `--ok` green only on the fixed one.
- Theme: **DARK FIRST.** Design, check contrast and judge everything in dark (`:root` = dark tokens, ignores OS setting). Light is a secondary nice-to-have, already baked in: `:root[data-theme=light]` tokens + top-right sun/moon toggle (persisted in `localStorage.vizTheme`). Only use CSS vars for color so both themes work; never hardcode hex in content.

## Icons — Phosphor
- Loaded: `https://unpkg.com/@phosphor-icons/web@2.1.1`. Usage: `<i class="ph ph-database"></i>` (outline, default), `<i class="ph-fill ph-warning-circle"></i>` (filled: status/emphasis — error, success, the focal node), `ph-bold` for tiny sizes.
- Common: `ph-user` client, `ph-browser`, `ph-device-mobile`, `ph-globe` internet, `ph-cloud`, `ph-hard-drives` server, `ph-database`, `ph-table`, `ph-lightning` function/worker, `ph-queue`/`ph-stack` queue, `ph-arrows-clockwise` retry/cron, `ph-lock-key` auth, `ph-key`, `ph-webhooks-logo` webhook, `ph-plugs-connected` API, `ph-code` code, `ph-file-ts`/`ph-file-js`, `ph-git-branch`, `ph-currency-dollar` money, `ph-chart-line`, `ph-warning-circle` (bad), `ph-check-circle` (ok), `ph-x-circle`, `ph-clock` latency, `ph-funnel` filter, `ph-shuffle` split, `ph-envelope`, `ph-bell`, `ph-gear`.
- One icon per node. Never decorative icons in text.

## Animation — PlanetScale-blog refined (engine in template)
- Easing everywhere: `cubic-bezier(.2,.8,.2,1)` entrance, `cubic-bezier(.4,0,.2,1)` loops.
- Entrance: nodes fade+rise 6px, staggered 40ms; edges draw in after nodes.
- Data flow: on every edge where data moves → `flow:true` gives marching dashed accent stroke + a packet dot gliding along the path (eased, ~2.2s). Direction = data direction.
- Moving border: add class `live` to nodes actively processing/receiving data → rotating conic-gradient border in accent. Use on 1–3 nodes max (the hot path).
- Failure: edge `state:'bad'` → red, packet stops halfway and fades (data never arrives). Node class `bad` → red border + filled icon.
- Fix: edge/node `ok` → green.
- Subtle > flashy: no bouncing, no scaling, no glow spam. `prefers-reduced-motion` disables all of it.

## EDGES API (template JS)
```js
const EDGES = [
  // [fromId, toId, label?, opts?]
  ['client', 'api', 'POST /click', { flow: true }],
  ['api', 'db', 'insert', { flow: true, state: 'bad' }],
  ['api', 'queue', '', { dashed: true }],          // optional / async path
  ['worker', 'db', '', { flow: true, side: 'v' }], // force vertical anchors ('h' | 'v')
];
```
Node ids = element `id`. Anchors and curves are computed automatically and recalculated on resize.
