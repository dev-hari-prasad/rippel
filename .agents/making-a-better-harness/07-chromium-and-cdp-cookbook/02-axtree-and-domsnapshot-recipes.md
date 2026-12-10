# 07.2 — `Accessibility.getFullAXTree` & `DOMSnapshot` Recipes

How to implement Asidewright-level **70% smaller, high-signal snapshots** cleanly over CDP.

---

## 1. Two-Call Atomic Observation

For each attached frame `sessionId` (main frame + active OOPIFs):
1. `Accessibility.getFullAXTree({ depth })` — pulls semantic roles, accessible names, values, focus state (`focused`), disabled/checked/expanded states, and `backendDOMNodeId`.
2. *(When geometry/visibility/SoM needed)* `DOMSnapshot.captureSnapshot({ computedStyles: ["display", "visibility", "opacity", "pointer-events", "cursor"], includeDOMRects: true })` — captures layout bounding boxes and computed styles in one call without per-node IPC chatter.

---

## 2. Heuristic Pruning Rules (Where the 70% Token Savings Come From)

1. **Skip `ignored: true` AXNodes** (unless they are `iframe` roots linking to child sessions).
2. **Collapse empty `generic`, `none`, and `StaticText` duplicates:**
   - If a `button` or `link` already carries `name: "Submit"`, drop its redundant child `StaticText "Submit"`.
   - Collapse single-child `generic` / `LayoutTable` chains so tree indentation doesn't burn whitespace tokens.
3. **Elevate clickable `<div>`s & `<span onClick>`s:**
   - Check `AXNode.properties` for `clickable: true` or `cursor: pointer` from `DOMSnapshot`, promoting them to interactive refs even when developers forgot `role="button"`.
4. **Drop off-screen / zero-area invisible nodes** (keeping a flag if scrollable off-screen content exists below the fold).
5. **Stitch OOPIFs inline:**
   - Where an `Iframe` node appears in `f0`, inline its child `sessionId`'s pruned tree (indented under `[frame f1: https://...]`) so the LLM sees one unified document!

---

## 3. Resolving a Virtual Ref (`@e14`) Back to an Action

Store a generation-scoped map `Map<RefId, { sessionId, backendNodeId, role, name, box? }>`:
1. `DOM.scrollIntoViewIfNeeded({ backendNodeId })` on `sessionId`.
2. Get live coordinates via `DOM.getContentQuads({ backendNodeId })` (or `DOM.getBoxModel`).
3. Verify the node isn't occluded via `DOM.getNodeForLocation({ x, y, includeUserAgentShadowDOM: true, ignorePointerEventsNone: true })`.
4. Dispatch trusted CDP input (`Input.dispatchMouseEvent`) — or invoke `DOM.resolveNode` + `Runtime.callFunctionOn` when explicit JS inspection is requested.
5. Bump `generation` counter on navigation (`Page.frameNavigated`) or new snapshot so stale refs fail fast with `browser_ref_stale`.
