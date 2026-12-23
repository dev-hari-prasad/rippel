# AGENTS.md — Ripple Browser Engineering Guide

This repository contains **Ripple Browser**, an open-source AI-first browser built on Helium/Chromium (`core/`, `platforms/macos/`) with a shared BYOS agent orchestrator (`orchestrator/`) and browser-native WebUI (`agent-ui/`).

---

## Project To-Do Tracker (`to-do.md`)
- **`to-do.md` at the repository root is the single source of truth for our active to-do list.**
- **Do NOT proactively act on items in `to-do.md` on your own.** Only work on a to-do item when the user explicitly asks you to pick it up.
- Whenever tasks are added, reprioritized, or completed at the user's request, update `to-do.md` so it stays current across sessions.

---

## Core Tech Stack & Architectural Decisions

### 1. Browser UI (`agent-ui/` & Built-in WebUIs) — **Preact + Vite + TypeScript + Tailwind/shadcn**
- **Standard choice for all browser UIs:** Use **Preact** (`preact`, `preact/hooks`, `@preact/preset-vite`) + **Tailwind CSS v4** + **shadcn-style primitives** (`src/components/ui/` with `cva`, `clsx`, `tailwind-merge`) styled with **Bencho-inspired** tactile surfaces & spring micro-interactions.
- **Icons:**
  - **UI icons:** Use **Hugeicons** (`@hugeicons/react` + `@hugeicons/core-free-icons`) via `AppIcon` (`src/components/ui/Icon.tsx`), falling back to **Phosphor Icons** (`@phosphor-icons/react`) when a Hugeicons glyph is unavailable.
  - **App, model & brand icons:** Use `@ridemountainpig/svgl-react` (`src/components/ui/BrandIcon.tsx` — e.g. `ClaudeCode`, `OpenCodeLight`, `OpenAILight`, `GoogleAntigravity`, `GitHubLight`, `Stripe`, etc.). If a brand/model icon is not available in `@ridemountainpig/svgl-react`, fetch the official SVG from the open web (`svgl.app` / brand kit).
  - **Rule (No `box-shadow`):** Never use `box-shadow` (`shadow-*`) anywhere in the UI (especially never on app/model/brand icons, cards, buttons, or inputs) unless very explicitly requested. Use crisp hairline borders and surface contrast instead.
- **Why Preact:**
  - Keeps built-in Chromium WebUIs (`chrome://ripple-agent`, Blink Vault panel, approval cards) tiny (~4 KB runtime) with instant Side Panel cold-start and low per-window memory overhead.
  - Preserves JSX/hooks ergonomics and React ecosystem compatibility via `preact/compat` (`@preact/preset-vite` aliases `react`/`react-dom` automatically if a third-party library needs them).
  - Familiar to all contributors and coding agents (`Claude Code`, `OpenCode`, `Codex`, `Antigravity`).
- **Rule:** Do not re-introduce `react` / `react-dom` or `@vitejs/plugin-react` into `agent-ui/`. Always import from `preact` and `preact/hooks` (and use `e.currentTarget` in DOM event handlers).

### 2. Security & Secret Isolation (`orchestrator/src/vault/`) — **Browser-Native UI & Protection Layer**
- **Chromium Password Manager is the store; Blink is the UI + protection layer:** Re-enable Chromium/Brave's native `PasswordStoreInterface` (`Login Data` + OS Keychain `OSRipplept`) in `core/` (rather than inventing a separate Blink secret database). Blink stores **only** non-secret agent policies (`~/.ripple/blink-policies.json`), never passwords or card numbers.
- **No standalone browser extension for Vault:** Blink Vault is integrated natively via `orchestrator/src/vault/` + `agent-ui/` WebUI + `core/chromium/chrome/browser/ripple/` (`RipplePasswordProtectionBridge`).
- Never inject extension content scripts into untrusted pages for secrets, never store secrets in `localStorage`/`chrome.storage`, and never return plaintext secrets to LLM prompts, snapshots, or HTTP/JSONL responses.
- Always use blind CDP injection (`vault.fill(ref, itemId)`) with immediate `activeTab.origin === item.allowedOrigin` re-verification and hard-disable Vault in Incognito containers.

### 3. Central Agent Orchestrator (`orchestrator/`) — **TypeScript (Node 20+ ESM)**
- Single shared harness for **Claude Code**, **OpenCode**, **Codex**, and **Antigravity** (`src/providers/`).
- Exposes lean surfaces (`Ripplewright` REPL + `bash`, or 4-tool minimal Browser MCP) over multiplexed CDP (`Target.setAutoAttach({ flatten: true })`), keeping system + tool prompt overhead minimal.
- Persists threads as append-only JSONL trees (`parentId`), isolates coding work via `.ripple/worktrees/<thread-id>` + ports `4100..4199`, and takes shadow-Git pre-turn checkpoints for 1-click rollback.
- **Go sidecar (`orchestrator-go/`):** A single static Go binary port (`CGO_ENABLED=0`, darwin/arm64) of the same orchestrator. It is wire-compatible with the TS version: the same HTTP/WS API on `127.0.0.1:4280`, the same `RIPPLE_*` env vars and ready line, and the same `~/.ripple` JSONL/policy formats. Run it with `npm run dev:go`. Use the standard library first and keep dependencies minimal (`coder/websocket`, plus `goja` for the REPL). Keep packages under `internal/` small with `context.Context` cancellation. Any API change must land in both implementations until the TS orchestrator is retired.

### 4. Chromium/Ripple C++ Hooks (`core/chromium/chrome/browser/ripple/`)
- Put new Ripple C++ files under `core/chromium/chrome/browser/ripple/` and keep upstream `.patch` edits minimal per `core/CONTRIBUTING.md`.
- Local Chromium compilation requires ~100+ GB disk space and runs via `.github/workflows/build.yml`; iterate locally on `orchestrator/` and `agent-ui/` against prebuilt binaries or unit/integration suites.
- **Single-folder local macOS build policy:** All local macOS build artifacts, downloaded Chromium sources, caches, and outputs (`download_cache/`, `src/` or `build_root.sparsebundle` mounted at `/Volumes/RippleBuild` when the repo path contains spaces, `src/out/Default/`, `src/out/Dev/`, `ccache/`, `.vpython-root/`, `.cipd_cache/`, `subs.tar.gz`, `namesubs.tar`, `build.log`, and the `.dmg`) MUST remain inside the single folder `platforms/macos/build/` (already gitignored). Always set `CCACHE_DIR`, `CCACHE_MAXSIZE=40G`, `VPYTHON_VIRTUALENV_ROOT`, and `CIPD_CACHE_DIR` inside `platforms/macos/build/` (or `/Volumes/RippleBuild`) so nothing leaks outside that folder.
- **Fast local C++ dev loop vs. release builds (macOS arm64, 16 GB RAM):**
  - **C++ iteration (`out/Dev`):** Always iterate on C++ Views / `core/chromium/chrome/browser/ripple/` via `platforms/macos/ripple-dev.sh` against the component build `out/Dev` (`is_component_build = true`, `is_official_build = false`, `use_thin_lto = false`, `enable_dsyms = false`, `symbol_level = 0`), initialized once via `platforms/macos/ripple-devbuild.sh` (~3–4 hours one-time, ideal overnight). Once `out/Dev/Ripple.app` exists, `ripple-dev.sh` auto-selects it and incremental edits relink a single component `.dylib` in **~15–30s** instead of relinking the monolithic `out/Default` ThinLTO framework (~6m).
  - **Responsiveness settings:** Target `arm64` only with `nice -n 15` and `-local_jobs 4 --fast_local` (override via `LOCAL_JOBS`). Do **not** wrap builds in `taskpolicy -b` — on Apple Silicon it pins compilers and linkers to the 2 Efficiency cores and makes builds 3–4× slower. `nice -n 15` yields Performance cores to foreground apps automatically while `-local_jobs 4` caps compiler RAM under ~4 GB to prevent swap.
  - **Keep `out/Default` for releases only:** Reserve `out/Default` for official ThinLTO + PGO release builds (`platforms/macos/build.sh` / CI). Never toggle `is_official_build` or `use_thin_lto` inside `out/Default/args.gn` (ThinLTO `.o` files are LLVM bitcode and changing them forces a full ~93k-file recompile).
  - **UI & Orchestrator iteration:** Use `npm run dev` or `npm run dev:go` (<2s hot reload) — never trigger Chromium C++ rebuilds for `agent-ui/`, `orchestrator/`, or `orchestrator-go/` changes.

---

## Verification Commands

- **Orchestrator:** `cd orchestrator && npm run typecheck && npm run build && npm test`
- **Orchestrator (Go):** `cd orchestrator-go && go vet ./... && go test -race ./... && go build ./...` (or `make verify`; `make release` builds the static darwin/arm64 binary)
- **Agent UI (Preact):** `cd agent-ui && npm run typecheck && npm run build`
