# 02.1 — Accessibility Trees, Snapshot Compression, and Ref Stabilization

Why did Aside beat Playwright MCP by **15 percentage points** on Online-Mind2Web (`99.0%` vs `84.0%`) and compress snapshots by **70%** vs `agent-browser`? A major part is how the accessibility tree (AXTree) is pruned, formatted, and stabilized.

---

## 1. Raw DOM vs. Stock AXTree vs. Asidewright / `semantic_v2`

| Representation | Typical Token Size (Complex SPA) | Failure Mode |
| :--- | :--- | :--- |
| **Raw `DOM.getDocument` / `innerHTML`** | **50,000–200,000 tokens** | 90% `<div>`/`<span>`/Tailwind classes; triggers context rot and truncation |
| **Stock `Accessibility.getFullAXTree`** | **4,000–15,000 tokens** | Still contains deep `generic`/`none` wrapper chains, redundant static text nodes, and unstable node IDs across re-renders |
| **Pruned AXTree + Refs** (`Asidewright`, `cua-driver semantic_v2`, `agent-browser -i`) | **800–3,000 tokens** (**70% smaller** than `agent-browser` in Aside's `aside.com/sota` benchmark) | Must handle custom clickable `<div>`s (`cursor: pointer`), hidden iframes, and stale ref errors gracefully |

---

## 2. How to Engineer a SOTA Snapshotter Over CDP

Combine `Accessibility.getFullAXTree` + `DOMSnapshot.captureSnapshot` (or lightweight `Runtime.evaluate` / `DOM.getBoxModel` heuristics) in **one fast pass**:

1. **Prune Intermediate Wrapper Nodes:**
   - Collapse `generic`, `none`, `presentation`, and layout-only `group` nodes that have no semantic role, label, or interactive handler — lifting their meaningful children up one level.
2. **Pack High-Signal LLM Hints Upfront:**
   - Aside specifically notes adding:
     - **Focus state** (`focused: true` — crucial so the agent knows which input already has caret focus)
     - **Iframe ID** (`frame: f2` — eliminates cross-frame selector confusion)
     - **Clickable / interactive state** (catching React/Vue `<div onClick>` elements that lack `role="button"` by checking `AXNode.clickable` / computed cursor / event listeners)
     - **Value / checked / disabled / expanded states**
3. **Prioritize Critical Content Above Truncation:**
   - Put page title, URL, active modal/dialog state, and interactive refs at the **top** or grouped cleanly by region (`outline` + `action refs` + `content_refs` as in Cua Driver's `semantic_v2`), so truncation never hides the primary CTA.
4. **Scoped & Paginated Snapshots:**
   - Support `scope_ref` (zooming into a single modal, table, or sidebar), `query` filtering, and continuation tokens (`snapshot.continuation`), avoiding full-page dumps on every click.

---

## 3. Ref Stability & Stale-Ref Recovery

A classic bug in browser harnesses (explicitly highlighted in Aside's Cua Driver Bench post):
- After clicking a dropdown or typing in a search box, element indices shift (`@e12` becomes `@e15`), or an async re-render invalidates `backendNodeId`.
- **Two-part defense for Ripple Browser:**
  1. **Generation-stamped refs** (like Cua Driver's `p1:7`, `p2:3` where `p1` is snapshot generation): reject stale refs deterministically with `browser_ref_stale` instead of silently clicking the wrong button!
  2. **Deterministic Playwright locators in REPL:** Because Aside's REPL uses Playwright's locator API (`getByRole('button', { name: 'Submit' })`) backed by the snapshot, the agent can combine **semantic locators** (resilient to minor DOM shifts) with **ref IDs** (fast and unambiguous).
