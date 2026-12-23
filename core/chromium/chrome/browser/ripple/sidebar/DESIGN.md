# Ripple sidebar: design note

Goal: a vertical sidebar that looks and behaves like Arc, Zen and Dia. It is
built natively in Chromium Views and driven by `TabStripModel`. It is not a
WebUI page or an extension overlay.

## What the reference browsers do

Zen facts were read from `zen-browser/desktop` (branch `dev`). Arc and Dia
facts come from public material: Arc's help center refused automated fetches,
so its numbers come from third-party guides; Dia's come from its official
changelog.

| Behavior | Arc | Zen | Dia |
|---|---|---|---|
| Sidebar width | resizable | 230 px default on macOS, 169 min, 500 max; collapses below 60 px (`ZenVerticalTabsManager.mjs`) | resizable, rubber-bands at its limits |
| Favorites / Essentials grid | shared across Spaces, up to 12 | `#zen-essentials`: 4 columns, 4 px gap, 46 px tiles, max 12, 1 column when collapsed (`vertical-tabs.css`) | Cmd+Shift+D adds a tab to Favorites |
| Pinned tabs | per Space, above a divider | per workspace (`ZenPinnedTabManager.mjs`) | Arc-style, "back to pinned URL" |
| Clear | on the divider, Cmd+Shift+K, archives Today tabs | on the divider (`ZenSpace.mjs`); keeps selected, audible, PiP and WebRTC tabs; shows an undo toast | sidebar button that closes all unpinned tabs |
| New tab | "+ New Tab" row at the top of Today | `#tabs-newtab-button` at the top of normal tabs | setting to put new tabs at the top |
| Spaces switcher | footer: icons, "+", archive | footer `zen-sidebar-foot-buttons`: 32 px buttons, 3 px gap, 8 px dot when a space has no icon, inactive spaces at 70% opacity (`zen-workspaces.css`) | swipe or Ctrl+1–9 between profiles/Spaces |
| Switch gesture | two-finger swipe (unverified) | swipe in `ZenSpacesSwipe.mjs`; wraps around | swipe, secondary mouse wheel |
| Collapse / peek | Cmd+S hides the sidebar | compact mode: slides off-screen, a ~1 px sliver is the hover target, shows in 0.25 s, hides in 0.15 s | Focus Mode reveals controls on hover |
| Split view | yes | up to 4 tabs, grid / vsep / hsep (`ZenViewSplitter.mjs`) | — |

## What Chromium and Ripple already provide (reused, not duplicated)

Chromium 159 already ships a native Views vertical tab strip
(`VerticalTabStripRegionView`, `TabStripView`, `TabCollectionNode`). Ripple's
`patches/ripple/ui/layout/*` tune it. Ripple reuses:

- **Vertical tab list, driven by `TabStripModel`:** tab groups, pinned tabs,
  drag-and-drop reorder, close, audio and other alert indicators, hover cards.
  Upstream `TabStripView` + `TabDragHandler` + Ripple `drag-to-pin.patch`.
- **Essentials / Favorites grid:** pinned tabs as square tiles in a grid
  (Ripple `pins-ui.patch`, `ripple_pinned_tab_container_view_vertical_layout.cc`).
- **Collapse to an icon strip, expand on hover, resize:**
  `VerticalTabStripStateController`, `VerticalTabStripExpandOnHoverLock`,
  `ResizeArea`.
- **Compact / peek mode:** the sidebar is hidden and floats in from the
  window edge on hover (Ripple `zen-mode.patch`, `FloatingStyle::kDetached`).
- **Split view:** upstream split tabs (`SplitTabView`).
- **Two-finger swipe between Spaces:** `VerticalTabStripFocusSwipeController`
  already rotates the focused tab group.
- **Hiding the horizontal tab strip:** the Ripple vertical layout
  (`prefs::kRippleLayout == kVertical`) already turns it off.

## What Ripple adds (this directory)

### Spaces: isolated browsing identities, not tab groups

A Space is an Arc-style identity. Every Space except Home is a Ripple (Brave)
**container**: its own `StoragePartition` (`partition_domain="containers"`,
`partition_name=<id>`), with separate cookies, logins, storage, cache and
service workers, in the same Profile and the same window. Home is the default
partition. History, bookmarks, saved passwords, extensions and settings stay
shared (as in an Arc profile shared by several Spaces).

- `ripple_spaces_model.*` (`:spaces`): prefs (`ripple.spaces.list`, the ordered
  container ids that are Spaces; `ripple.spaces.active`), the per-window
  active Space (`RippleSpaceState`, unowned user data), a tab's Space (= its
  container id), and `IsInActiveSpace()` for the tab strip views.
- `ripple_space_controller.*`: switch, create (new container + Space), clear;
  the window tint via `Widget::SetUserColorOverride(space color)`; the rule
  that the active tab always belongs to the active Space; closing a Space's
  last tab opens a fresh tab in it instead of jumping Space.
- Containers do the isolation already: navigations and popups keep their
  partition, sessions restore it (`containers+<id>:` URL prefix). Ripple adds
  one hook: tabs opened with no source page go into the window's active Space
  (`containers_navigator_utils.cc`).
- The tab strip shows only the active Space's unpinned tabs
  (`UnpinnedTabContainerView::IsChildVisibleInContainer`). Favorites (pinned
  tabs) are shared by all Spaces, as in Arc.

### Sidebar chrome (Arc/Zen look)

```
[● ● ●] [toggle] ........ [ext][menu] [<] [>] [⟳]   toolbar row 1
[ URL pill .................................... ]   toolbar row 2
[ tile ] [ tile ] [ tile ]                          favorites, 3 across, 44 DIP
(icon) Space name ......................... Clear   RippleSpaceHeaderView
  tab rows, selected = light pill
+ New tab
[downloads] ....... (home) • ● • ....... [+]       RippleSpacesBarView
```

- The toolbar heads the expanded sidebar: the frame layout puts the top
  container in the sidebar column and runs the page up to the window top;
  `ToolbarView` switches to `ripple::CalculateSidebarToolbarLayout()` through
  the `kSidebarToolbarLeadingInsetKey` view property. Collapsed, right-aligned
  or Zen mode fall back to the normal toolbar row.
- Favorites: 44 DIP tiles, at most three per row, translucent fill, no
  outline. Tab rows: 34 DIP, radius 10.
- Translucency: Ripple's native frame materials (macOS vibrancy) are offered
  by default; turn on in Settings → Appearance.

## Toggle

- `chrome://flags/#ripple-sidebar` (`ripple::kRippleSidebar`, on by default):
  vertical default, sidebar toolbar, tiles, Spaces UI.
- Spaces need `chrome://flags/#ripple-containers`, now on by default.
- Back to horizontal tabs: right-click a tab → Switch to Horizontal Tabs.

## Known deviations and follow-ups

- Clear browsing data and site settings only cover the default partition, so
  they do not reach Spaces' data yet (deleting a Space's container does).
- Moving a tab to another Space needs a reload in the new partition; there is
  no UI for it yet. No rename/colour/delete menu for Spaces yet either.
- A Space cannot yet be bound to a separate Chrome profile (Arc allows this).
- No auto-archive timer, no undo toast for Clear; strings are English literals.
- The omnibox popup is only as wide as the sidebar.
