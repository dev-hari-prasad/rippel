# AGENTS.md — Ripple Browser Engineering Guide

This repository contains **Ripple Browser**, an open-source AI-first browser built on Helium/Chromium (`core/`, `platforms/macos/`) with a shared BYOS agent orchestrator (`orchestrator/`) and browser-native WebUI (`agent-ui/`).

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

### 4. Chromium/Helium C++ Hooks (`core/chromium/chrome/browser/ripple/`)
- Put new Ripple C++ files under `core/chromium/chrome/browser/ripple/` and keep upstream `.patch` edits minimal per `core/CONTRIBUTING.md`.
- Local Chromium compilation requires ~100+ GB disk space and runs via `.github/workflows/build.yml`; iterate locally on `orchestrator/` and `agent-ui/` against prebuilt binaries or unit/integration suites.

---

## Verification Commands

- **Orchestrator:** `cd orchestrator && npm run typecheck && npm run build && npm test`
- **Agent UI (Preact):** `cd agent-ui && npm run typecheck && npm run build`
