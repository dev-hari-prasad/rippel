# Plan 05 — Ripple UI Kit (Native-First, Custom Only Where We Differ)

**Goal:** Keep Ripple cheap to rebase, accessible, and attractive to an acquirer. To do that, use stock Chromium UI for everything Chromium already has. Build a small shared kit only for the surfaces that are uniquely Ripple: sidebar, Spaces, New Tab page, agent and Vault. The kit is made from Chrome's own primitives (`views::`, `ui::ColorProvider`, `DialogModel`) so it themes, scales and stays accessible the way Chrome does.

**North star:** reach a million users, then sell. The fork's patch surface is the asset; every upstream screen we restyle is a liability on each 4-week Chromium rebase.

---

## 1. The Rule (applies to every new UI change)

| Surface | Approach |
| :--- | :--- |
| Settings, app menu, permission prompts, downloads, password manager, omnibox popup, extensions, history/bookmarks pages | **Stock Chromium.** Do not restyle. Patch upstream only for behaviour, never for looks. |
| Vertical sidebar, Space switcher, Space editor, folders, favourite tiles, bottom Spaces bar | **Ripple native kit.** Chrome views + Chrome colour IDs, code under `chrome/browser/ripple/`. |
| New Tab page, agent chat, Blink Vault panel, approval cards | **agent-ui (Preact).** Uses the same tokens as the native kit. |

Review checklist for any UI PR:
- [ ] Is this a surface Chromium already ships? If yes, leave it stock.
- [ ] Does it reuse a kit component instead of drawing its own?
- [ ] Are its colours from the token file, not hard-coded `SkColor`/hex values?
- [ ] Does it work in dark mode, high contrast and with keyboard only?
- [ ] Does it add zero, or only a few, lines to upstream `.patch` files?

---

## 2. Shared Design Tokens (single source of truth)

- [ ] `core/chromium/chrome/browser/ripple/ui/ripple_tokens.h`: radii (pill, tile, bubble), spacing scale, icon sizes, the 8 Space accent colours, and hover/selected alphas (currently `0x59` fill and so on).
- [ ] Register Ripple colour IDs (`kColorRippleSpaceAccent`, `kColorRippleSidebarBackground`, …) in a colour mixer, so themes, dark mode and high contrast flow through `ui::ColorProvider`. No raw `SkColor` in views.
- [ ] `agent-ui/src/styles/tokens.css`: the same values as CSS variables, consumed by Tailwind v4 `@theme`.
- [ ] One small script (`scripts/gen-tokens.mjs`) that generates both files from `design/tokens.json`, so they never drift.

---

## 3. Native Kit Components (`chrome/browser/ripple/ui/`)

Extract these from the existing sidebar code; don't write them fresh:

| Component | Extract from | Used by |
| :--- | :--- | :--- |
| `RippleTile` (rounded accent tile + icon) | `SpacePreview` in `ripple_spaces_bar_view.cc` | Space editor, switcher, favourites |
| `RippleIconCell` (selectable icon button) | `SpaceIconCell` | Space editor, future icon pickers |
| `RippleSwatch` (colour circle with ring + dot) | `SpaceSwatch` | Space editor, folder colours |
| `RippleHoverPill` (hover/press pill background) | `RippleSpaceHeaderView` | Switcher, sidebar rows, footer buttons |
| `RippleIconGlyph` (Material Symbols icon by name) | `GetSpaceIcons()` helpers | Everything with an icon |
| `ShowRippleBubble(...)` helper | `ShowSpaceDialog` (`BubbleDialogModelHost` + `CustomView`) | Space editor, folder editor, quick settings |

- [ ] New `BUILD.gn` target `//chrome/browser/ripple/ui`, which the sidebar depends on.
- [ ] Move the classes and keep behaviour identical, so the change can be checked by screenshot.
- [ ] Each component: `SetAccessibleName`, focus ring through `views::FocusRing`, and hover colours from tokens.
- [ ] Unit tests (`ripple_ui_unittest.cc`) for selection state and accessible names.

---

## 4. agent-ui Kit Alignment

- [ ] Map `src/components/ui/` primitives (Button, Popover, Chip, Tile) to the shared tokens.
- [ ] Move the NTP-local styles (`.ntp-pop*`, `.ntp-chip*`, `.ntp-h*` in `src/ntp/ntp.css`) into reusable `Popover`, `Chip` and `ListRow` components.
- [ ] Keep the existing rules: Preact only, Hugeicons through `AppIcon`, hairline borders, no `box-shadow`.

---

## 5. Keep the Fork Thin

- [ ] Audit `core/patches/ripple/ui/ripple-browser-ui.patch` (37 files today). For each hunk, ask: can it move into `chrome/browser/ripple/` behind a small hook? Target: the patch touches only layout and registration points.
- [ ] Revert any purely cosmetic upstream edits that the kit makes unnecessary.
- [ ] Track patch size per release in CI (line count of `core/patches/ripple/**`) and flag growth in review.

---

## 6. Order of Work

1. Tokens file + colour mixer (§2). Unblocks everything else.
2. Extract the native kit from the sidebar (§3). No visual change.
3. Align agent-ui primitives (§4).
4. Patch slimming pass (§5).
5. New features (folder editor, quick settings, Vault entry point) are built only from the kit.

**Done when:** every Ripple surface pulls colours and sizes from one token source, no Ripple view hard-codes a colour, stock Chromium screens are untouched visually, and the UI patch is smaller than it is today.
