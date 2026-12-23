# Plan 06 — Ripple Shield (Rebranded uBlock Origin, Upstream-Friendly UI Refresh)

**Goal:** Ship the bundled ad and tracker blocker as **Ripple Shield**, with a refreshed UI that matches the Ripple kit (Plan 05). Never fork uBlock Origin's logic: Ripple's changes sit as a thin, separate layer on top of an untouched upstream release, so updating to a new uBO version is a one-line bump.

**Why not `adblock-rust`:** it would add a Rust toolchain to the build and a native engine we'd have to maintain ourselves. A bundled extension that we restyle is far less work and gets upstream's filter engine and list updates for free.

---

## 1. How It Works Today (Ripple)

- `core/deps.ini` → `[ublock_origin]` pins a release zip from `imputnet/uBlock` (currently `1.77.4-4`, an MV2 build tracking gorhill/uBlock) and unpacks it to `third_party/ublock`.
- Ripple patches load it as a **component extension** (`patches/ripple/core/ublock-*.patch` in `patches/series`): resource packaging, install-as-component, default config, Ripple services, DNS uncloaking, selector tokens. `patches/ripple/ui/ublock-show-in-settings.patch` lists it in Settings.
- The manifest is patched in `ublock-setup-sources.patch` (adds a fixed `key`, so the extension ID stays stable).

We build on this; we don't replace it.

---

## 2. Principles (Upstream-Friendly)

1. **Upstream stays pristine.** `third_party/ublock` is always the unmodified release zip. No edits to uBO's JS logic, filter engine or messaging.
2. **Ripple changes are an overlay**, applied after download by `core/ripple/shield/apply_overlay.py`. `overlay/` holds files that *replace* upstream ones wholesale (icons, logo); `ripple-shield.css` is the theme.
3. **Don't add or remove files casually.** The list of bundled extension files is compiled into the browser binary (`ublock_resources_map`), so changing it means a full relink, and a mismatch crashes on launch. `overlay/` may only replace existing files (enforced). The one deliberate exception is `add/`: the Ripple popup (see §4b). Changing *what* is in `add/` needs a relink; changing the popup's contents does not.
4. **Ripple patches stay untouched**, so Ripple rebases still apply cleanly. Ripple-specific hooks go in `core/patches/ripple/shield/`.
5. **Everything we change is published** (GPLv3): the overlay folder is the complete set of our modifications.

---

## 3. Rebrand

- [x] **Name:** override `extName` / `extShortName` in `_locales/*/messages.json` → "Ripple Shield". Override only those keys through a merge step; never replace whole locale files.
- [x] **Icons:** replace `img/icon_*.png` and `img/ublock.svg` with Ripple Shield icons (all sizes, plus the toolbar's disabled/off states).
- [x] **Attribution (About pane done; `chrome://credits` still to do):** a "Based on uBlock Origin by Raymond Hill and contributors (GPLv3)" line in the Shield **About** pane, plus an entry in `chrome://credits` and the third-party licenses page. Keep every upstream copyright header.
- [ ] **No trademark use:** don't use "uBlock" or "uBlock Origin" in the product name, toolbar tooltip, Settings label or marketing. Mention it only in the attribution.
- [ ] Update the Settings label from `ublock-show-in-settings.patch` through a Ripple string override, not by editing the Ripple patch.

---

## 4. UI Refresh (CSS-Only Layer)

uBO's popup and dashboard are plain HTML/CSS with CSS variables (`css/themes/default.css`, `css/common.css`, `css/popup-fenix.css`, `css/dashboard*.css`). Restyle by overriding those variables and adding rules on top:

- [x] `ripple-shield.css`: map uBO's CSS variables to Ripple tokens (`agent-ui/src/styles/tokens.css` from Plan 05): surfaces, ink, accent, radii, spacing, font stack. Hairline borders, no `box-shadow`.
- [x] Appended to `css/themes/default.css`, which every uBO page loads, so no HTML edits and no new files are needed. Surface overrides key off uBO's own `:root.light` / `:root.dark` classes so ink and surfaces always match.
- [ ] **Popup refresh:** larger "big power switch" in Ripple accent, the counters as Ripple tiles, and the per-site toggles (media, fonts, JS, popups) as kit-style icon cells. Do this with CSS only (layout via grid, hide/reorder with `order`). Don't change DOM IDs uBO's JS relies on.
- [ ] **Dashboard refresh:** Ripple typography and spacing, Ripple-styled tabs and checkboxes, dark mode via `prefers-color-scheme`, and `color-scheme` set so native controls match.
- [ ] **Leave power-user screens as they are** (logger, element picker, "My filters" editor). Apply only the token colours there.
- [ ] **Accessibility check:** contrast in light and dark, focus rings visible, keyboard order unchanged.

## 4b. Ripple Popup (Preact, replaces uBO's toolbar popup)

The popup is the screen people see daily, so it is rebuilt rather than reskinned. Settings pages keep the CSS reskin.

- [x] Source: `agent-ui/src/shield/` (`Popup.tsx`, `api.ts`, `shield.css`), shadcn-style zinc + Ripple teal, spring switches, count-up stats, staggered entry, reduced-motion respected, no box-shadow.
- [x] Build: `cd agent-ui && npm run build:shield` → `core/ripple/shield/add/` (`ripple-popup.html`, `js/ripple-popup.js`, `css/ripple-popup.css`; fixed names, CSP-safe).
- [x] Talks to uBO only through its public popup messages via `vAPI.messaging` (`getPopupData`, `toggleTrustedStatus`, `toggleHostnameSwitch`, `launchElementPicker`, `reloadTab`, `gotoURL`). Loads uBO's own `vapi*.js`; no uBO code changed.
- [x] Manifest `default_popup` → `ripple-popup.html`; uBO's full popup stays reachable from the footer "Advanced" link.
- [ ] Translate the popup strings (currently English) through `_locales`.
- [ ] Smoke test on uBO bumps: open the popup on a test page and assert the counts load.

**Later, optional:** a native Ripple shield indicator in the sidebar or omnibox (blocked count, on/off for this site) that reads state through uBO's existing extension messaging. Only once the CSS layer is stable, and only through public messages, never by patching uBO's internals.

---

## 5. Build Integration

- [x] `core/ripple/shield/apply_overlay.py`: runs after the downloads step, before GN. It copies the overlay files, merges the locale keys, applies `html-links.patch`, then checks a manifest of expected upstream files. If one moved or was renamed, it fails loudly instead of silently skipping.
- [x] Hooked in as `ripple_shield` in `platforms/macos/devutils/shared.sh`: runs at the end of `prepare_sources` (CI `building.yml` and `build.sh`) and in `dev.sh` setup; `he shield` runs it on its own. Tested on a fresh 1.77.4-4 zip in both orders (before and after Ripple's manifest patch).
- [ ] **Fast iteration:** for CSS-only changes, rebuild just `ublock_resources.pak` and relink. Better still, load `third_party/ublock` unpacked from a dev profile to iterate with no browser rebuild at all.

---

## 6. Updating uBO (the payoff)

1. Bump `version` + `sha256` in `[ublock_origin]` of `core/deps.ini`.
2. Run `apply_overlay.py`: the three link hunks and the file manifest check tell you right away if upstream moved anything.
3. Screenshot the popup and dashboard in light and dark, and compare.

Target: a routine uBO update takes **under 30 minutes**, and most of that is the screenshot check.

- [ ] CI job: on every new `imputnet/uBlock` release, open a PR that bumps `deps.ini` and runs the overlay check.

---

## 7. Order of Work

1. Overlay folder + `apply_overlay.py` + attribution (§2, §3, §5). Ships the rename with zero visual risk.
2. Token-mapped `ripple-shield.css` for the popup (§4).
3. Dashboard pass (§4).
4. Update automation (§6).
5. Optional native shield indicator.

**Done when:** the toolbar, Settings and popup say "Ripple Shield" with Ripple's look; attribution and source for our changes are public; `third_party/ublock` matches the upstream zip byte-for-byte apart from the overlay; and a uBO version bump needs no hand edits.
