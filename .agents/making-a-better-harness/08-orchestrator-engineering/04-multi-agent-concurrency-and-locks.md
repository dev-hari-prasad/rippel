# 08.4 — Multi-Agent Concurrency & Resource Conflict Prevention

Running **Claude Code**, **OpenCode**, **Codex**, and **Antigravity** concurrently inside one browser creates four classic collision hazards. `Session Router` in `orchestrator/` prevents all four systematically.

---

## 1. The Four Collision Hazards & Deterministic Fixes

| Hazard | What Breaks Without Protection | Ripple Browser Fix in `orchestrator/` |
| :--- | :--- | :--- |
| **1. Git `.git/index.lock` & file clobbering** | Two agents editing the same checkout fail on lockfiles or overwrite each other's patches | **One `git worktree` per active coding thread**; serialize merges back to `main` via an explicit user-approved merge step |
| **2. Local dev-server port collisions (`:3000`)** | Agent A and Agent B both run `npm run dev` on port `3000`; browser checks the wrong worktree's app | **Dynamic Port Allocator** in `Session Router` injects `PORT=<allocated>` (e.g., `4100..4199`) into each worktree's env and binds its Ripple tab to `localhost:<allocated>` |
| **3. Browser tab / cookie interference** | Agent A logs out of staging while Agent B is testing an admin flow on the same origin | **Ripple Container Binding:** Each concurrent session binds to a distinct Ripple Container (`StoragePartition`) + tagged `tabId`s; tabs cannot be mutated across sessions |
| **4. OS Mouse / Focus / Clipboard fights** | Two agents using `computer.*` or foreground focus overwrite the system clipboard or steal focus | **Strict Single-Foreground Mutex + Clipboard Avoidance:** Use background CDP/`Ripplewright` (`Input.insertText`, zero clipboard!) and background `cua-driver` delivery; acquire a global foreground mutex only for Tier-4 Rung-4 foreground actions |
