# Ripple Browser — To-Do Tracker

Single source of truth for planned, in-progress, and completed work across Ripple Browser (`core/`, `platforms/macos/`, `orchestrator/`, `orchestrator-go/`, `agent-ui/`).

> **Agent rule:** Do not proactively start or implement items from this file unless the user explicitly asks you to work on them.

---

## Browser Performance Optimization Index (10x Speed Roadmap)

| # | Optimization | Expected Impact | Platforms | Safety | Status |
|---:|---|---|---|---|---|
| 1 | Fix silent PGO fallbacks + Ripple PGO profile + startup orderfile | -10–25% cold start, +10–20% runtime | All (layout tool per OS) | Very safe (PGO fix) | Pending |
| 2 | Unlock Finch-gated features (Skia Graphite on Metal/D3D12/Vulkan + V8/PartitionAlloc) | Major GPU/frame-time & JS gains | All (GPU backend per OS) | Medium (needs driver testing) | Pending |
| 3 | Re-enable zero-leakage local preloading (`kPrewarm` + pointerdown preconnect) | -100–400 ms per navigation | All | Very safe | Pending |
| 4 | Eliminate uBlock Origin double-DNS & IPC tax (DNS coalescing + native fast path) | -40–80 MB RAM, -10–50 ms/req | All | Medium / High (native rewrite) | Pending |
| 5 | Apple Silicon `-mcpu=apple-m1`, ThinLTO tuning, `symbol_level=0`, drop `libvulkan.dylib` | Faster alloc/locks, smaller binary | macOS (x64 `-march` on Win/Linux) | Medium | Pending |
| 6 | Aggressive frame throttling (`kThrottleUnimportantFrameRate`), `kBoostClosingTabs`, low-fat Agent Tabs | -30–50% RAM, smoother 120 Hz | All | Very safe (upstream flags) | Pending |
| 7 | Defer startup `KeyedService` init + SQLite WAL/`mmap` | -20–40% cold start | All | Medium (race/crash testing) | Pending |
| 8 | Moonshot: Zero-copy native DOM/AX bridge over `RippleLocalBridge` | Eliminates CDP/Inspector overhead | All | High (major C++ work) | Pending |
| 9 | Default to static Go sidecar + non-blocking orchestrator I/O + pipelined CDP | Instant sidecar & agent turns | All | Very safe | Pending |
| 10 | Code-split `agent-ui/` + kill New Tab polling/re-render storm | ~20 KB New Tab, instant UI | All | Very safe | Pending |

---

## Priority 0 — Native UI Polish & Bugs (left unfinished when usage limits ran out)

Reference screenshots: `.agents/references/ui-todo-2026-12-14/`

- [x] **Omnibox popup top row bleeds through in sidebar mode** (`02-sidebar-omnibox-line-color.webp`, `03-omnibox-popup-top-row-bleed.webp`)
  - Clamped `TopBackgroundView` cutout in `rounded_omnibox_results_frame.cc` AND moved the toolbar permanently across the top in vertical tabs mode (`UpdateRippleSidebarToolbar`), eliminating sidebar omnibox cramping/bleed and detached popups.
- [x] **Shield (adblock) popup: even padding around the toggle + Option E stats layout** (`01-shield-popup-toggle-padding.webp`, `04-shield-popup-toggle-closeup.webp`)
  - Updated `core/ripple/ublock-switch.css` + `third_party/ublock/css/popup-fenix.css`: removed top divider (`hr[data-more="a"]`), centered & nudged `#switch`, and styled `#basicStats` as Option E (green hero row + straight 1px divider + 2 compact rows).
- [x] **Vertical tab strip shows a scrollbar with only a few tabs** (`05-sidebar-tabs-scrollbar.webp`)
  - Fixed `VerticalTabStripRegionView` flex ordering (`tab_strip_view` `.WithOrder(1)` vs `bottom_button_container_` `.WithOrder(2)`) so the tab strip takes full available height before the bottom spacer expands, and initialized `RoundedScrollBar::Thumb` at opacity `0.0f` so the overlay scrollbar only appears on actual overflow.
- [ ] **Keychain permission prompt at launch**
  - Ripple asks for macOS Keychain access on every launch (other Chromium builds don't). This is likely the `Ripple Safe Storage` item's ACL being bound to a different code signature (DMG vs. local ad-hoc `out/Default`/`out/Dev` builds). Prevent it: `ripple-dev.sh` already passes `--use-mock-keychain`, so the prompt shows on Finder/DMG launches. Use a stable signing identity for local and DMG builds, and check that `OSCrypt`/`PasswordStore` don't touch the Keychain eagerly at startup.
- [x] **Arc-style folders in the sidebar**
  - Upgraded vertical tab groups into Arc/Dia/Zen folders: `34px` rows with `10px` hover pill, closed/open folder icons (`kFolderIcon` / `kFolderOpenIcon`), Medium titles + `"Untitled Folder"` fallback, `>` / `v` chevrons, `16px` child indentation with a `1px` translucent tree guide hairline, and natural `"Add tab to new folder"` / `"Remove from folder"` menu wording. Also removed the duplicate Downloads button from the bottom Spaces bar and left-aligned Space icons.
- [x] **Crash: replacing a tab in a split view aborted the browser** (`00-crash-split-tab-replace.webp`)
  - `ripple::IsInActiveSpace` iterated a split `TabCollection` that was already destroyed mid-update. `UnpinnedTabContainerView::LayoutManager::IsChildVisibleInContainer` now walks the view nodes' tab children instead (`core/patches/ripple/ui/ripple-browser-ui.patch`). **Source fixed, not yet compiled into a build.**
- [x] **`out/Default` lost its incremental build state** → **unblocked via `out/Dev`**
  - Ran `ccache -M 40G` and finished the one-time `out/Dev` component build (`/Volumes/RippleBuild/src/out/Dev/Ripple.app`). `ripple-dev.sh` now auto-selects `out/Dev` for ~15–40s incremental C++ rebuilds (`out/Default` remains reserved for overnight/CI release builds).

---

## Priority 0.5 — Sidebar Audit Fixes (UI/UX + Technical), audited 2026-12-16

Full read-only audit of `core/chromium/chrome/browser/ripple/sidebar/` (~14.7k lines) against `DESIGN.md` in that folder. Every item below was found by reading the code; line numbers are approximate (as of 2026-12-16). All paths below are relative to `core/chromium/chrome/browser/ripple/sidebar/` unless stated.

**How to work on these**
- Edit sources in `core/chromium/...` (repo). `platforms/macos/ripple-dev.sh` rsyncs them into `/Volumes/RippleBuild/src/chrome/browser/ripple/` and builds `out/Dev` (~15–40s incremental). Never touch `out/Default`.
- Use `/Volumes/RippleBuild/src` (Chromium 159, not a git checkout) to grep and confirm that each API, header and `ColorId` exists before you use it.
- No `box-shadow`-style effects (glows, drop shadows). Use hairline borders and surface contrast instead.
- New `BUILD.gn` deps go in this folder's `BUILD.gn`, in the `sidebar` or `spaces` target.
- ⚠️ **Partial edits already in the tree:** a fix attempt was cut off by usage limits. It left **uncompiled, unreviewed** changes in `ripple_folders_model.{h,cc}` (likely a new batch `RemoveItemsFromFolder`) and `ripple_media_library.{h,cc}` / `ripple_media_library_mac.mm` (thread-safety and cache work). Review them with `git diff` before you build. Keep them or revert them; they do not cover all of S1, S4 or S15.

### S0. Patch drift: repo does not reproduce the dev build (blocker, do first)
- [ ] **Upstream-file edits exist only in `/Volumes/RippleBuild/src`, not in `core/patches/`.**
  - `core/patches/ripple/ui/ripple-browser-ui.patch` (~L661, ~L699) reads `tab_strip_view->ripple_folders_section_`, `ripple_new_tab_button_` and `is_collapsed_`. The patch never declares them. Only the build tree's `chrome/browser/ui/views/tabs/vertical/tab_strip_view.{h,cc}` (~L213–217, ~L298) has them.
  - `VerticalTabStripRegionView::OnSpaceEditorRequested` (build tree `chrome/browser/ui/views/frame/vertical_tab_strip_region_view.{h:158,cc:1803}`) constructs `RippleCreateSpaceView`. That wiring is in no patch. Without it, "New Space…" and "Edit Space…" do nothing.
  - A clean checkout plus the patches will either fail to compile or lose features.
  - **Fix:** the build tree has no `.git`. Diff it against pristine Chromium 159.0.8154.58 sources (the tarball in `platforms/macos/build/download_cache/`) for every file under `chrome/browser/ui/views/{tabs,frame,toolbar}` and `chrome/browser/ui/tabs`. Fold the deltas into the right `core/patches/ripple/ui/*.patch`. Then test a clean apply with the `core/` patch tooling (see `core/CONTRIBUTING.md`).

### S1. Folders: use-after-free from synchronous rebuild (crash, high)
- [x] **`ripple_folders_section_view.cc` ~L2921:** the `kFoldersPref` observer calls `Rebuild()` synchronously, and `Rebuild()` (~L2972, ~L2994) calls `RemoveAllChildViews()`. Any code that writes the pref and then touches `this`, a row or a card is a use-after-free. Known sites:
  - "Unpack tabs to Today" (~L2311–2334). `MoveFolderItemOutToToday(browser_, …, on_height_changed_)` passes members by reference. `RemoveItemFromFolder` (~L260) rebuilds, so the callback and `browser_` are used after the card is freed.
  - The item context menu "Move out to Today" (~L1046) passes the row's own `folder_id_`, `item_` and `on_tabs_changed_` by reference.
  - `FolderSplitRow` `kSplitCmdMoveOut` and `RemoveAll` (middle-click or menu) (~L1341, ~L1689–1693) loop over the row's own `items_` and call `RemoveItemFromFolder` once per item. The first call frees the row.
  - Dragging a split out (~L2746 → ~L326–328) passes `row_->folder_id_` by reference.
  - **Fix (root):** make the observer coalesce the rebuild and run it asynchronously. Add a `rebuild_pending_` flag and a `base::WeakPtrFactory<RippleFoldersSectionView>` (last member), and `PostTask(FROM_HERE, BindOnce(&RebuildIfPending, weak))`. Keep the synchronous `Rebuild()` only in the constructor and `AddedToWidget`.
  - **Fix (call sites):** copy every argument into locals before the first pref write. Change helper signatures to take values instead of references to members.
  - **Fix (batch):** add `RemoveItemsFromFolder(PrefService*, folder_id, std::vector<id>)` to `ripple_folders_model.{h,cc}` and run it in one `ScopedListPrefUpdate`, so multi-item removals cause one rebuild instead of N. (This may already be partly written; see the warning above.)
  - The rebuild also runs inside `OnSplitTabChanged` (~L2831–2849) while `TabStripModel` is mid-mutation. The async rebuild fixes that too.
  - Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S2. Create-Space popovers: dangling widget pointers (crash, high)
- [x] **`ripple_create_space_view.h` ~L84–86, `.cc` ~L895/905/930/970–979:** `icon_widget_`, `theme_widget_` and `info_widget_` are raw pointers to `NATIVE_WIDGET_OWNS_WIDGET` bubbles. Those bubbles close themselves on Escape or when they lose focus. `ClosePopovers()` (called from Submit, Cancel, opening another picker, and the destructor) then calls `w->IsClosed()` on freed memory.
  - **Fix:** store `base::WeakPtr<views::Widget>` from `widget->GetWeakPtr()`, or use a `views::WidgetObserver` that nulls the pointer in `OnWidgetDestroying`.
  - Also in this file:
    - Escape cancels only while the textfield has focus (~L843–856). Fix: `AddAccelerator(ui::Accelerator(ui::VKEY_ESCAPE, ui::EF_NONE))` on the view.
    - The destructor doesn't undo the live preview tint set by `ApplyPreviewTint` (~L815–817). Fix: call `controller_->ApplyTint()` unless Submit ran.
    - `controller_` is a raw pointer to a controller owned by `RippleSpacesBarView`. Fix: hold a `WeakPtr` (needs S6's `GetWeakPtr()`).
  - Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S3. New split tabs bypass the Space container (isolation bug, high)
- [x] **`ripple_universal_search_view.cc` ~L1751–1767 ("New Split Tab") and `ripple_split_pane_toolbar.cc` ~L525–533 (`ReplacePartnerWithNewTab`).** Both call `content::WebContents::Create(CreateParams(profile))` and `InsertWebContentsAt` directly. As a result:
  - The containers hook (`containers_navigator_utils.cc`) never runs, so the tab lands in the default partition, not the active Space's `StoragePartition`.
  - `RippleSpaceController::OnTabStripModelChanged` (`ripple_space_controller.cc` ~L432–441) then switches the window to Home, and the split spans two Spaces.
  - `TabHelpers::AttachTabHelpers` is skipped, so the tab has no session, favicon or find helpers.
  - The index `InsertWebContentsAt` returns is ignored. When the active tab is pinned the model moves the index, so `AddToNewSplit({insert_idx})` splits the wrong tab.
  - **Fix:** open the tab with `NavigateParams params(browser, GURL(chrome::kChromeUINewTabURL), ui::PAGE_TRANSITION_TYPED); params.disposition = NEW_BACKGROUND_TAB; Navigate(&params);` (or `chrome::AddAndReturnTabAt`). Take the real index from `GetIndexOfWebContents(params.navigated_or_inserted_contents)`, then call `AddToNewSplit` with the correct indices.
  - Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S4. QuickLook thumbnails: cross-thread `ImageSkia` + leaks (technical, high)
- [x] **`ripple_media_library_mac.mm` ~L200–218:**
  - The QuickLook completion handler runs on a QL background queue and builds a `gfx::ImageSkia` there. The cache lambda stores it (`ripple_media_library.cc` ~L196–204) and the UI thread reads it. That trips `ImageSkia` sequence DCHECKs in debug builds and is a data race in release.
    - **Fix:** call `image.MakeThreadSafe()` before posting, or post the `NSImage` to the main thread and convert it there.
  - The callback is held as a raw `new`'d pointer captured by the block, so it leaks if QL never completes (for example at shutdown).
    - **Fix:** `base::CallbackToBlock` or a `__block` holder with proper ownership.
- [x] **`ripple_media_library.cc` ~L41, ~L112–115, ~L198–201:**
  - The thumbnail cache key leaves out mtime, so an edited file keeps its stale thumbnail.
  - The cache holds up to 240 full-resolution `ImageSkia` (~100 MB worst case) and clears everything when full.
  - **Fix:** add `modified` to the key and switch to `base::LRUCache` with a byte budget.
  - Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S5. Universal search: stale and drifting results (technical/UX, high)
All in `ripple_universal_search_view.{h,cc}`.
- [x] **Stale history rows:** `RunQuery` (~L1366–1385, ~L1376–1380) clears every result list except `history_items_`. Rows from the old query stay on screen, and Enter can open them, until new results arrive. They never clear if the history service is null. **Fix:** clear `history_items_` with the others.
- [x] **Selection drift:** the selection is a flat index (~L1629–1647, ~L1706, ~L2048–2061). When async history rows arrive they are inserted above Downloads and Settings, so the highlighted row silently becomes a different item before Enter. **Fix:** save the selected item's identity (kind plus url, guid or subpage) before the rebuild and look it up again afterwards.
- [x] **Stale tab index:** `tab_index` is captured when the query runs (~L1422, ~L1786). If a tab closes or moves while the popover is open, Enter activates the wrong tab. **Fix:** store a `tabs::TabHandle` and resolve the index with `GetIndexOfTab` when the item is activated.
- [x] **Dangling raw pointers:** `space_controller_`, `anchor_` and `browser_` (`.h` ~L129–131) are raw. The controller is owned by `RippleSpacesBarView` (`ripple_spaces_bar_view.h` ~L85), and the bubble's async close can outlive it. **Fix:** `base::WeakPtr<RippleSpaceController>` (needs S6) and `views::ViewTracker` for the anchor.
- [x] **Repeated thumbnail requests:** every keystroke or arrow key rebuilds the tiles and calls `LoadMediaThumbnail` again for each uncached tile, up to 30 (~L1891–1907). **Fix:** keep a `pending_thumbs_` set and cache small or failed results so they aren't requested again.
- Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S6. Spaces controller correctness (technical, medium)
`ripple_space_controller.{h,cc}`:
- [x] Add a public `base::WeakPtrFactory` and `GetWeakPtr()`. S2 and S5 need them.
- [x] **Container that isn't a Space (~L68–71, ~L436–441):**
  - An active unpinned tab in a container that is not in `ripple.spaces.list` (a plain Brave container or a restored session) sets `active_space_id` to an id that isn't a Space.
  - The header and tint fall back to Home, but the tab strip filters on that bogus id.
  - **Fix:** map unknown ids to `kHomeSpaceId` in `GetSpaceIdForTab` and `SetActiveSpace`.
- [x] **`DeleteSpace` (~L266–292) only handles its own window:**
  - Tabs of that Space in other windows are left in a deleted container that `IsInActiveSpace` can never show again.
  - It also closes pinned Favorites in that container without warning.
  - **Fix:** walk all windows (`GetAllBrowserWindowInterfaces()` or this version's equivalent) and close or migrate their tabs. Skip pinned tabs, or say in the dialog text that they are affected.
- [x] **Clear → Undo (~L335–353; header ~L415–427):**
  - Undo calls `chrome::RestoreTab` N times. Tab restore is profile-wide, so a tab closed in any other window during the 6 s undo window gets restored instead.
  - `closed` is counted even when a `beforeunload` handler blocks the close.
  - Indices go stale while tabs close.
  - **Fix:** close tabs by `TabHandle` (or `TabStripModel::CloseTabs`). Record the `TabRestoreService` entry ids (or `SessionID`s) Clear produced and restore exactly those (`RestoreEntryById`).
- [x] **Unpinning the active Favorite of another container (~L388–405)** leaves the active tab outside the active Space. **Fix:** when `tab->IsActivated()`, call `SetActiveSpace(GetSpaceIdForTab(tab))`.
- [ ] **Ownership (low):** the controller (window state plus `RippleSpaceState` user data) is owned by a footer view (`ripple_spaces_bar_view.h` ~L85). `RippleSpaceHeaderView::ShouldShow` is decided once, in the `TabStripView` constructor. **Fix (later):** move it to a `BrowserWindowFeatures` member.

Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S7. Theme picker: pref writes every drag frame (perf/jank, medium)
- [x] **`ripple_theme_picker_view.cc` ~L258–261, ~L363–371; header ~L232–238; bar ~L403–410:**
  - Each drag event on the colour pad, and on `WaveSlider`, calls `SetSpaceColor`. That rewrites the whole containers list pref.
  - The write fires `NotifySpacesChanged` in every window, which runs `RebuildSpaceButtons` and `SetUserColorOverride` (a full theme recompute) on every frame.
  - **Fix:** while dragging, preview only with `SetUserColorOverride` or `ApplyPreviewTint`. Save the pref once, on mouse release or when the bubble closes.
- [x] **No way back to the default theme:** nothing ever emits `std::nullopt`, so a Space or Home can never go back to following the browser theme, although the header comment `.h` ~L29 promises a reset. **Fix:** add a "Default" swatch that calls `on_color_changed_.Run(std::nullopt)`.
- [x] **Swatch names and null check:** every swatch is named "Preset color" and has no tooltip (~L401). `GetColorProvider()` is dereferenced without a null check (~L431). **Fix:** name each swatch by its hue ("Rose", "Coral", …) and add the null check.
Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S8. Split-pane drag: leftover state and clipping (technical/UI, medium)
`ripple_split_pane_drag.{h,cc}`:
- [x] **Drag state left behind:** if the drag handle is destroyed or hidden mid-drag, `OnSplitDragEnded` is never called (~L79, ~L224–244). The floating preview widget and the delegate's drag state stay behind. **Fix:** in the destructor, `if (dragging_ && delegate_) delegate_->OnSplitDragEnded(false);`.
- [x] **No Escape:** Escape cannot cancel a drag, so release always commits. **Fix:** a pre-target key handler on the widget during the drag that ends it with `commit=false` and releases capture.
- [x] **Dangling `card_view_`:** the preview widget is a child of `parent_widget`. If the window closes mid-drag, `card_view_` (a `raw_ptr`) dangles, and `PulseSwapFeedback` and `CloseWithAnimation` dereference it (~L113–114, ~L425–426, ~L464–489). **Fix:** make the preview a `views::WidgetObserver` on both widgets. In `OnWidgetDestroying`, null `card_view_` and reset `widget_`.
- [x] **Clipped animation:** the lift (1.18x) and close (1.12x) animations scale the card layer above 1.0, but the widget is exactly `card_size_`, so the corners and border get cut off (~L430–440, ~L488–489). **Fix:** make the widget bigger by `ceil(card * 0.18 / 2)` and inset the card, or animate from 0.94 to 1.0.
- [x] **Handle not accessible:** the drag handle is icon-only with no name, role or tooltip (~L71–77). **Fix:** `SetTooltipText(u"Drag to move pane")`, role `kButton` with an accessible name.
Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S9. Sidebar toolbar layout overlaps (UI, medium)
`ripple_sidebar_toolbar_layout.cc`:
- [x] **Buttons on top of the URL bar (~L157–184):** Back, Forward and Reload are moved before the code checks whether the location bar fits. When `loc_right - loc_left < 120`, the bar stays where it was and the buttons land on top of it. The moved buttons are never checked against other children (home, extensions). **Fix:** work out `loc_left` first and return before changing anything if it doesn't fit; clamp `nav_right` to the next visible sibling.
- [x] **Gaps in the trailing row (~L70–83):** once a wide trailing button doesn't fit, smaller ones further left can still fit, which leaves gaps and an odd order. The comment at `.h` ~L49 doesn't match the code. The leading button (~L52–58) is placed without any fit check. **Fix:** once one trailing item doesn't fit, hide all the rest. Check the leading button's fit. Update the comment.
Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S10. Folders: perf and pref churn (technical, medium)
`ripple_folders_section_view.cc`:
- [x] **Write on every split removal:** `ClearFolderSplitId(prefs, "", id)` (~L2896) runs whenever any split is removed in the window. `ScopedListPrefUpdate` always notifies, so each call is a Preferences disk write plus a rebuild in every window. The loop at ~L2897–2909 is redundant. **Fix:** check read-only with `GetList()` whether any item has that `split_id`, and open the update only if one does.
- [x] **Work on every animation frame:** each expand/collapse frame calls `NotifyLayoutChanged` (~L2203 → ~L2961), which runs `UpdateActiveItemVisuals` and walks every tab. `HalfCell::SetLiveState` (~L1209–1226) has no early-out, so every frame rebuilds three vector images and a tooltip per split cell. **Fix:** during the animation only `InvalidateLayout()` and run `on_layout_changed_`; refresh the visuals when it ends. Early-return in `SetLiveState` when nothing changed.
- [x] **New tabs show in Today instead of their folder:** tabs are tagged with `SetWebContentsFolderItemId` only after insert and after the rebuild (~L2269–2286, ~L363–395). After "New tab" and "Add current tab" nothing refreshes, so the tab stays in Today and the folder row isn't highlighted. **Fix:** tag the tab before inserting, or call `NotifyLayoutChanged()` afterwards (holding `section_` in a local).
Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S11. Space header never shows the Space name (UI, high visibility)
- [x] **`ripple_space_header_view.cc` ~L330–332, ~L486–492:**
  - `title_` never gets text, and `SetVisible(false)` is never undone because `SetCollapsed(false)` returns early when the value hasn't changed.
  - The "(icon) Space name ……… Clear" row from DESIGN.md never renders.
  - **Fix:** in `Update()`, call `title_->SetText(active.name)`, make it visible when the sidebar isn't collapsed, and add the Space icon.
- [x] **Clear/Undo button (~L448–449):** it is `SetVisible(false)` unless hovered, so keyboard and VoiceOver users can't reach it. In Undo mode the tooltip still says "Close this Space's unpinned tabs". **Fix:** also show it on focus within, or always show it when `can_clear` and fade only the opacity. Update the tooltip with the text.
- [x] **Dead code (~L61–261, ~L553–605):** `ShowSwitcher`, `SpaceSwitcherContent`, `menu_spaces_` and the `SimpleMenuModel::Delegate` overrides can't be reached (`OnMousePressed` returns false). `SpaceSwitcherContent::anchor_` would also dangle. **Fix:** delete them, or wire them up with a `ViewTracker`.
Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S12. Delete Space dialog defaults to Delete (UX, medium)
- [x] **`ripple_spaces_bar_view.cc` ~L430–435:** the irreversible "Delete Space" dialog makes Delete the default button, so pressing Enter wipes the Space's cookies and logins. **Fix:** `builder.OverrideDefaultButton(ui::mojom::DialogButton::kCancel)`.
Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S13. Universal search UX (UX, medium)
`ripple_universal_search_view.cc`:
- [x] **Enter opens Ask AI:** typing selects index 0, which is always "Ask AI" (~L1127, ~L1650–1655). Typing "gmail" and pressing Enter opens the agent, not the Gmail tab. **Fix:** when the query isn't empty, select the first match that isn't AI.
- [x] **Full rebuild per arrow key:** arrow keys rebuild every row, and nothing scrolls the selection into view, so past ~9 rows it goes off-screen (~L1711–1713, ~L2061). The rebuild also drops hover and press state. **Fix:** keep row pointers, toggle a `SetSelected()` on them, then `row->ScrollViewToVisible()`.
- [x] **Media grid arrows:** the grid has 3 columns, but Up/Down move by 1 and Left/Right do nothing (~L1147–1153). **Fix:** Up/Down move by `kGridCols`, Left/Right by 1.
- [x] **Popover jumps:** it is anchored at the bottom and calls `SizeToContents` on every rebuild, so its top edge jumps on each keystroke (~L1715, ~L1920). **Fix:** keep a stable height while a query is active.
- [x] **Preview drag never starts:** `MediaThumbView` sets `SetCanProcessEventsWithinSubtree(false)` (~L623, ~L1973–1974), so dragging from the preview card can't begin. The 0.45 opacity set in `OnWillStartDragForView` (~L1289) is only reset by tiles, on mouse release. **Fix:** let the preview thumb accept events, and restore the opacity in an `OnDragDone()` override.
Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S14. Folders UX polish (UI, medium)
`ripple_folders_section_view.cc`:
- [x] **Double-click also collapses:** double-clicking a header to rename it also toggles collapse, because the first release has `GetClickCount()==1` (~L1828–1846). **Fix:** delay the toggle with a `base::OneShotTimer` for the double-click interval and cancel it on click count 2.
- [x] **Rows spill during animation:** `items_box_` has its own layer and is laid out at `max(remaining_h, full_h)`, but the card doesn't clip it, so while a folder expands or collapses its rows draw over the next card (~L2139). **Fix:** the card gets `SetPaintToLayer()`, `layer()->SetMasksToBounds(true)` and rounded corners.
- [x] **Radius and hover:** `kRowCornerRadius = 8` (~L106, used ~L917/1269/1876), but DESIGN.md says 10. Header hover uses `kColorToolbarInkDropHover`, item hover uses the tab background at alpha 0x6B. **Fix:** set the radius to 10 and share one hover/pressed painter across all row types.
- [x] **Drop on a collapsed folder:** it uses stale child bounds and usually inserts at index 0 (~L2072–2093). **Fix:** `if (!items_box_->GetVisible()) return folder_.items.size();`.
- [x] **No tooltips:** labels fade at the tail and ignore events, so long titles have no tooltip (~L840–848, ~L1380–1388, ~L1761–1770). **Fix:** override `GetTooltipText` on the rows (title, plus URL for items).
- [x] **Dead class:** `FolderSectionDivider` (~L441–467) is never created. **Fix:** delete it, or add it in `Rebuild()` when `has_folders_`.
Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S15. Keyboard and VoiceOver accessibility across the sidebar (UX, high)
On macOS without Full Keyboard Access, almost no sidebar control is reachable with Tab.
- [x] **Folders (`ripple_folders_section_view.cc` ~L813–1177, ~L1184–1728, ~L1737–1890):**
  - Headers, item rows and split cells are plain `views::View`s with no focus, no focus ring, no role and no name, and the header doesn't report expanded/collapsed.
  - Right-click is handled in `OnMouseReleased`, so Shift+F10 and the menu key do nothing.
  - The ⋯ and action buttons appear only on hover.
  - **Fix:** `SetFocusBehavior(ALWAYS)`, `views::FocusRing::Install(this)`, role `kTreeItem` with name and expanded state. `OnKeyPressed`: Enter/Space opens or toggles, Delete removes. Use `set_context_menu_controller(this)`. Show the action buttons on `OnFocus`/`OnBlur` too.
  - Colour swatches (~L470–513): accessible names, role `kRadioButton` with checked state, focusable with a ring.
- [x] **Universal search (`ripple_universal_search_view.cc` ~L268, ~L418, ~L550, ~L839, ~L1131–1195):**
  - Focus never leaves the textfield, and rows have no list semantics, so VoiceOver can't follow arrow selection.
  - **Fix:**
    - `results_container_` gets role `kListBox` and each row `kListBoxOption` with `SetIsSelected`.
    - On each move, `search_field_->GetViewAccessibility().SetActiveDescendant(row)`.
    - Section headers get `kHeading`, and each row's description is its subtitle.
    - Handle `VKEY_TAB` to move focus to the footer tools, filter chips and preview actions, and make those `ALWAYS` with focus rings.
- [x] **`ripple_new_tab_button.cc` ~L33–38:**
  - It is a plain `View` with `Role::kButton`: no focus, no Enter/Space, no default action, so VoiceOver "press" does nothing.
  - **Fix:** derive from `views::Button` with `PressedCallback(chrome::NewTab)` and a highlight path generator. That also replaces the hand-rolled `pressed_` tracking.
  - Its colours also aren't refreshed when window activation changes (~L142–144).
- [x] **Spaces (`ACCESSIBLE_ONLY` everywhere):** the spaces bar ~L102, the header ~L74, the create view ~L131/239/386/489/583/640, and the theme picker ~L97/223/399/455/508. **Fix:** `ALWAYS` plus a FocusRing for primary controls. The colour pad and `WaveSlider` need arrow-key handling, `Role::kSlider` and `SetValue`.
- [x] **Split toolbar (`ripple_split_pane_toolbar.cc` ~L313–314):** on an inactive pane, Reload and the Split menu appear only on hover. **Fix:** also show them on focus within, and give the container role `kToolbar` with a name.
- [x] **Drag pill:** `ripple_drag_preview_view.cc` ~L35, the decorative pill, should be `GetViewAccessibility().SetIsIgnored(true)`.
Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S16. Hardcoded colours: break light mode and ignore the Space tint (UI, medium)
- [x] **Drag preview:** `ripple_drag_preview_view.cc` ~L52, ~L71, ~L161–173 hardcodes a blue pill, an `E8ECF4` tile at alpha 0x52, and a white stroke, icon and label, so it's nearly invisible in light mode. It also has no `OnThemeChanged`.
- [x] **Folder greys:** `ripple_folders_section_view.cc` ~L933, ~L1303, ~L1902, ~L491, ~L505 use `0x8E9399`, `0x8A9BA8` and `SK_ColorWHITE` fallbacks.
- [x] **Search:** `ripple_universal_search_view.cc` `SearchInputCard` uses white or black alpha (~L185–190), the drag card is `0x1E2026` or white (~L1215–1218), and the `HairlineDivider` fallback is white (~L164).
- [x] **Theme picker and create view:** `ripple_theme_picker_view.cc` pad background and text (~L276–278, ~L314) and `ripple_create_space_view.cc` hero cards (~L111–114) pick fixed RGB values by frame darkness.
- [ ] **Inactive windows:** every file reads `*FrameActive` ids, so nothing dims when the window is inactive.
- **Fix (all):** resolve colours from `GetColorProvider()` in `OnThemeChanged()`/`OnPaint` (`kColorTabForegroundInactiveFrameActive`, `kColorBubbleBackground`, `kColorLabelForeground`, `ui::kColorSysPrimary`, …), or add Ripple `ColorId`s to the mixer. Repaint from a `WidgetObserver` when window activation changes.
- Implemented by Antigravity (cut off by quota) and finished by Claude, compiles in out/Dev (2026-12-17), not yet tested by hand. Inactive-window dimming is still open.

### S17. Favorites and drag visuals (UI, medium)
- [x] **Drop zone sticks:** `ripple_favorites_drop_zone_view.h` ~L55–60 has no cancel path. `drag_revealed_` and `is_drag_hovering_` are cleared only by `ConsumeDropTarget()` or when the pointer leaves the band, so after a cancelled drag the "Drop to add to Favorites" zone stays on screen.
  - **Fix:** add a public `CancelDrag()` that clears both flags and calls `RefreshAppearance()` and `NotifyLayoutChanged()`.
  - Call it from the tab-drag end path (commit and cancel; find it with a grep in the build tree under `chrome/browser/ui/views/tabs`) and from `RemovedFromWidget()`.
- [x] **Glow halo:** `ripple_favorites_drop_zone_view.cc` ~L307–318 draws a radial-gradient glow behind the badge, which breaks the no-shadow rule. **Fix:** remove it or replace it with a hairline ring.
- [x] **Tile size:** `ripple_drag_preview_view.cc` ~L32 uses `kTileSize = 46`, but Favorites tiles are 44 DIP. **Fix:** share one constant with the pinned-grid layout.
Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S18. Small polish and correctness (low)
- [x] **Spaces bar size:** `ripple_spaces_bar_view.cc` ~L79 has `kButtonSize = 30`, but DESIGN.md (Zen) says 32 and the comment says 28. DESIGN.md also shows a "+" button the bar doesn't have; the sparkles button opens search instead.
- [x] **Footer gap:** `ripple_sidebar_footer.cc` ~L36/50 keeps a 4 px top margin above the Spaces bar even though the new-tab button above it is always hidden. Drop it. Also replace the unchecked `static_cast` at ~L62 with `views::AsViewClass`.
- [x] **Stale comment:** `ripple_sidebar_features.h` ~L22–24 says Spaces need tab-group focusing, but the code checks `containers::features::kContainers`.
- [x] **Press animation:** `ripple_press_animation.cc`:
  - ~L21–27, ~L54–57: calls `SetPaintToLayer()` lazily on first press and never removes the layer, causing first-press flicker and paint-order or clip escape. **Fix:** create the layer in each caller's constructor, or `DestroyLayer()` after the release animation if the helper created it.
  - ~L62–63: `AnimateZenTabOpen` runs before layout, so the pivot falls back to (100, 15) and the scale drifts sideways. **Fix:** pivot on the real bounds after layout.
  - It ignores reduced motion. **Fix:** skip the animation when `gfx::Animation::PrefersReducedMotion()`.
- [x] **Pinned URL change check:** `ripple_pinned_tab_state.cc` ~L64–65 has `HasPinnedTabUrlChanged` compare `GetVisibleURL()`, so fragment changes and pending navigations make "Reset to Pinned URL" flicker. **Fix:** compare `GetLastCommittedURL()` with the ref cleared via `GURL::ReplaceComponents`.
Implemented by Antigravity, compiles in out/Dev (2026-12-17), not yet tested by hand.

### S19. Pinned URL not persisted across restarts (functional, deferred)
- [ ] **`ripple_pinned_tab_state.cc` ~L29–39:** the pinned URL lives only in `WebContents` user data. On restore, `ripple_space_controller.cc` ~L93–99 seeds it from the current `GetVisibleURL()`, so after a restart "Reset to Pinned URL" goes back to wherever the tab was at shutdown.
  - **Fix:** persist it in the session's tab extra data (`SessionService::SetTabExtraData` / `sessions::SessionTab::extra_data`) and restore it from there.
  - Needs session-service plumbing outside the sidebar folder.

### S20. Verify after fixing
- [ ] Rebuild with `platforms/macos/ripple-dev.sh --once` (`out/Dev`) and check by hand:
  - Space create, edit and delete.
  - Clear → Undo with tabs closing in two windows.
  - Folders: move out, unpack, split move-out and drag-out (the S1 crash paths).
  - New Split Tab inside a non-Home Space (the tab must stay in that Space).
  - Search: Enter on a typed tab name.
  - Tab through the whole sidebar with VoiceOver on.
  - Light and dark themes with a Space tint.

---

## Priority 1 — Safe Cross-Platform Wins (No C++ Rebuild)

- [ ] **Code-split `agent-ui/` & stop the New Tab polling/re-render storm**
  - Dynamically import `App`, `VaultPanel`, and brand SVGs in `agent-ui/src/main.tsx` so New Tab ships a ~20 KB chunk instead of the 192 KB monolith.
  - Gate the 1s `setInterval` in `agent-ui/src/ntp/NewTab.tsx` to only run when a task is `working` (isolated in a leaf clock component).
  - Replace the 5s N+1 HTTP polling loop (`GET /threads` + `3 × GET /threads/:id/events`) with WebSocket push / summary endpoint and pause when `document.hidden`.
  - Keep one persistent WebSocket in `agent-ui/src/App.tsx`, memoize subtrees, `requestAnimationFrame`-batch streamed tokens, and use instant scroll during streaming.
- [ ] **Non-blocking orchestrator I/O & static Go sidecar defaults**
  - Stop reopening `<threadId>.jsonl` and rewriting `index.json` synchronously on every event before `BroadcastEvent` in `orchestrator-go/internal/threads/store.go` and `orchestrator/src/core/thread-store.ts` (keep active fd buffered, debounce `index.json` writes).
  - Cache `lastEventId` in `ThreadStore` and `--git-dir` per worktree; skip git checkpoints on browser-only threads and parallelize pre-turn checkpoint + memory load.
  - Pre-warm `BrowserPool` at daemon startup (`orchestrator-go/internal/agent/browserpool.go`) and add a ~30–50 ms flush timer to Go's token streamer (`orchestrator-go/internal/agent/agent.go`).
  - Default launcher to the prebuilt static Go binary (`CGO_ENABLED=0`) instead of `tsx` / `go run`.
  - Pipeline CDP commands in `ripplewright` (`Init()`, `ClickRef()`, skip redundant `Accessibility.enable`/`DOM.enable` on already-enabled OOPIFs, avoid full `DOMSnapshot` when not needed).

---

## Priority 2 — Safe Cross-Platform Chromium & Build Wins

- [ ] **Fix silent PGO fallbacks & train Ripple-specific PGO profiles**
  - Make `core/utils/pgo_profile.py` fail loudly on fetch/SSL errors in release builds (`platforms/macos/devutils/shared.sh`) instead of silently exiting `0` with zero PGO.
  - Add macOS `ui` + cold-startup + Ripple workload coverage in `core/devutils/pgo/train.py` (and fix `Ripple.app` → `Ripple.app` in `core/devutils/pgo/common.py`).
  - Add LLVM temporal PGO / `lld-macho` startup `-order_file` for macOS (and equivalent layout optimization on Linux/Windows).
- [ ] **Enable safe upstream Chromium frame & tab flags**
  - Turn on `kThrottleUnimportantFrameRate` and `kBoostClosingTabs` in `components/performance_manager/features.cc`.
- [ ] **Re-enable zero-leakage local preloading**
  - Separate local-only acceleration from Google telemetry in `core/patches/inox-patchset/modify-default-prefs.patch` and `core/patches/ripple/core/disable-google-features.patch`: re-enable `kPrewarm` (spare renderer pool) and pointerdown-only DNS+TLS preconnect.
- [ ] **Optimize Spaces so inactive Spaces don't put load on the system**
  - Auto-discard / freeze renderers, timers, media, and background work for tabs in inactive Spaces (e.g., via `TabLifecycleUnit` / `UrgentPageDiscarding` / `MemorySaver` policy on Space switch, with exemptions for audible/PiP/WebRTC/active-agent tabs).
  - Lazy-load / avoid instantiating views, favicons, and heavy UI subtrees for non-active Spaces until switched to, and keep Space theme/noise/backdrop rendering lightweight (cached layers/shaders, zero idle repaints).

---

## Priority 3 — Local Dev Build Pipeline

- [x] **Run overnight one-time `out/Dev` component build**
  - Completed (`platforms/macos/ripple-devbuild.sh`). `/Volumes/RippleBuild/src/out/Dev/Ripple.app` is built and ready; `ripple-dev.sh` now auto-selects `out/Dev` for fast component rebuilds.

---

## Priority 4 — macOS Tuning & Deeper Architectural Optimizations

- [ ] **Unlock Finch-gated performance features (Skia Graphite on Metal + V8/PartitionAlloc)**
  - Audit Chromium 159 `fieldtrial_testing_config.json` and explicitly default-enable `kSkiaGraphite` (Dawn/Metal on macOS, D3D12 on Windows, Vulkan on Linux) with persistent pipeline cache, plus proven V8 and PartitionAlloc tuning.
- [ ] **Apple Silicon compiler/linker tuning & packaging cleanup**
  - Pin `-mcpu=apple-m1` (LSE atomics, NEON/FP16/crypto), set `symbol_level=0` + `enable_stripping=true` in `platforms/macos/flags.macos.gn`, and test higher ThinLTO import limit with PGO.
  - Extend `core/patches/ripple/macos/respect-swiftshader-buildflag.patch` to stop bundling unused `libvulkan.dylib` on macOS.
  - Fix `.github/scripts/github_prepare_artifacts.sh` still referencing `Ripple.app` instead of `Ripple.app`, and replace `codesign --deep` in `platforms/macos/sign_and_package_app.sh`.
- [ ] **Eliminate uBlock Origin double-DNS & IPC tax**
  - Coalesce `HOST_RESOLVER_CANONNAME_FOR_UNCLOAKING` with the primary `HostResolverManager` cache and bypass `LookUpProxyForURL` when proxy config is direct (`core/patches/ripple/core/ublock-dns-uncloaking.patch`).
  - Long-term: evaluate a native `services/network/` static-rule fast path (`adblock-rust` / compiled table) so uBO's V8 process can suspend.
- [ ] **Cold-startup deferral & SQLite mmap/WAL**
  - Defer non-critical `KeyedService`s and component/extension update checks via `AfterStartupTaskUtils`; evaluate `PRAGMA mmap_size` + WAL mode for History, Favicons, and Login Data.
  - Keep `kRippleNativeFrameMaterials` off `MultiContentsBackgroundView` to preserve Viz occlusion culling; add a low-memory renderer profile for Ripple background agent tabs (`ripple_background_tab_guard.cc`).
- [ ] **Moonshot: Zero-copy native DOM/AX bridge over `RippleLocalBridge`**
  - Wire the Unix domain socket (`~/.ripple/bridge.sock`) in `core/chromium/chrome/browser/ripple/ripple_local_bridge.cc` to a binary C++ Mojo/Blink AX+DOM snapshot & blind-fill endpoint to bypass DevTools Inspector overhead.

---

## Onboarding & Agent Setup

- [ ] **Wire `Bring API key` (`byok`) flow after onboarding**
  - When `Bring API key` is selected in onboarding (`agent-ui/src/onboarding/Onboarding.tsx`), prompt for OpenAI / Anthropic / Gemini API key (stored securely, never in `localStorage`) and configure the default provider in the orchestrator.
- [ ] **Implement `Install local model` (`local-model`) flow**
  - Add local model runtime/download setup for high-RAM devices (with hardware/RAM check and clear resource warning), and connect it to the orchestrator's local model provider.

---

## Sidebar Media Library — Review & Optimization

- [ ] **Thoroughly review and optimize the integrated Sidebar Media feature (`core/chromium/chrome/browser/ripple/sidebar/ripple_media_library*` + `ripple_universal_search_view*`)**
  - **Index speed, scoping & stale-while-revalidate (`ripple_media_library_mac.mm`, `ripple_media_library.cc`):**
    - `MDQuerySetMaxCount(450)` runs before `ShouldSkipPath()`, so developer/build files inside skipped trees (`node_modules`, `.git`, `out/`, `Library`) can crowd out real user files; exclude build/dev paths directly in the Spotlight predicate or query scoped user folders (`~/Downloads`, `~/Desktop`, `~/Documents`, `~/Pictures`, `~/Movies`) alongside `kMDItemLastUsedDate` / `kMDItemIsScreenCapture` before falling back to `kMDQueryScopeHome`.
    - Serve cached items immediately on reopen (`QueryMediaLibrary`) and refresh silently in the background instead of flashing `Indexing recent files…` after the 15s TTL expires; consider a live `MDQuery` observer or incremental delta refresh instead of synchronous `kMDQuerySynchronous` re-queries.
    - Verify clean macOS TCC behavior (Spotlight metadata vs. thumbnailing/opening files in `Desktop`/`Documents`, iCloud Drive dataless files, missing-file cleanup).
  - **Thumbnails, thread safety & memory (`ripple_media_library_mac.mm`, `ripple_media_library.cc`):**
    - Move/convert `QLThumbnailGenerator` completion work cleanly: avoid calling `[NSWorkspace.sharedWorkspace iconForFile:]` / `NSImage` conversion on `QLThumbnailGenerator`'s arbitrary background queue without main-thread or pure `CGImage` safety, and replace raw `new`/`delete` callback pointer management with an ARC-safe Objective-C wrapper.
    - Replace the blunt `thumb_cache.clear()` at 240 entries with a real `base::LRUCache` keyed by `(path, mtime, size)`, throttle/prioritize visible-row thumbnail requests (instead of firing 24 concurrent QuickLook requests), and remove the duplicate per-popover `loaded_thumbs_` copy in `RippleUniversalSearchView`.
  - **Drag-and-drop, animation & inline viewer UX (`ripple_universal_search_view.cc`):**
    - **Critical fix:** Dragging from `MediaFileRowButton` / `MediaThumbView` inside the `BubbleDialogDelegate` (`close_on_deactivate = true`) can spin `views::DragDropClientMac::StartDragAndDrop()` in an unexited nested `base::RunLoop(kNestableTasksAllowed)` if the bubble deactivates/closes before `draggingSession:endedAtPoint:` fires (observed in live `sample` trace: re-entrant `CocoaMouseCapture::ActiveEventTap` → `DoDrag` → `StartDragAndDrop` freezing window/app close). Guard with `set_close_on_deactivate(false)` during an active drag (`OnWidgetDragDropWillStart`/`Completed`) and ensure `EndDrag()` / `CancelDragDropLoop()` unwinds cleanly if the widget closes mid-drag.
    - Restore `dragged_view` opacity/layer state cleanly after `OnWillStartDragForView`, polish the lift/drop animation, and test dropping into web dropzones (Gmail, ChatGPT, Slack) as well as Finder.
    - Add a visual thumbnail grid for **Images** / screenshots, tokenized prefix-weighted search ranking, `Space`/QuickLook/dimensions/media metadata in `RebuildMediaPreview`, and clean `Esc` navigation (`Preview → Media list → Search → Close`).
    - Implement cross-platform `OpenMediaFile`, `RevealMediaFile`, and `CopyMediaFileToClipboard` for non-macOS builds.

---

## Completed

- [x] **Zen Browser sidebar UX parity in native Views (`core/chromium/chrome/browser/ripple/sidebar/` + `core/patches/ripple/ui/ripple-browser-ui.patch`)**
  - Fixed vertical tab strip scrollbar overflow (`WithOrder(1)`/`WithOrder(2)` + overlay thumb starting at `0.0f` opacity), expanded Essentials grid up to 4 columns (`#zen-essentials`), added `ripple_pinned_tab_state.{h,cc}`, upgraded persistent per-Space folders (`RippleFoldersModel` + `RippleFoldersSectionView`) with live-tab `-` unload vs `×` remove, middle-click unload/remove, drag-to-reorder with Zen 2px drop indicator + dot, drag-between-folders & drag-out-to-Today, double-click rename, and full folder/item context menus (*Unload all open tabs*, *Unpack tabs to Today*, *Move to Space*, *Move Up/Down*), enabled Zen-style hover-revealed `Clear` + 6-second `Undo Clear` protecting folder/audible/PiP/WebRTC/multiselected tabs, and wired two-finger horizontal trackpad swipe to switch Spaces with wrap-around.
- [x] Completed one-time `out/Dev` component build (`/Volumes/RippleBuild/src/out/Dev/Ripple.app`) and set `ccache -M 40G` so `ripple-dev.sh` auto-uses `out/Dev` for fast (~15–40s) incremental C++ rebuilds.
- [x] Fix `platforms/macos/ripple-dev.sh` and `platforms/macos/ripple-devbuild.sh` (removed `taskpolicy -b`, kept `nice -n 15`, set `-local_jobs 4 --fast_local`, added `CCACHE_MAXSIZE=40G`, explicit `use_thin_lto = false` / `enable_dsyms = false` in `out/Dev`).
- [x] Document local macOS C++ dev vs. release build policy in `AGENTS.md`.
- [x] Write *Chromium from Scratch* handbook (`docs/chromium-from-scratch.html` + `~/Downloads/Chromium-From-Scratch.html`) with Inter font, dark mode, font-size controls, and 10 custom SVG diagrams.
