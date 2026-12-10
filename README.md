# Ripple Browser

An open-source AI-first browser built on [Helium](https://github.com/imputnet/helium), designed as a browser-native workspace for local coding agents (**Claude Code**, **Antigravity**, **OpenCode**, **Codex**).

## Monorepo Structure

```text
.
├── core/               # Chromium patches, custom C++ files, flags (from imputnet/helium via git subtree)
├── platforms/
│   └── macos/          # macOS build harness, Sparkle, signing & packaging (from imputnet/helium-macos)
├── agent-ui/           # Browser-native agent workspace UI (WebUI / extension)
├── orchestrator/       # Local bridge for Claude Code, Antigravity, OpenCode, and Codex
└── .github/            # Unified CI/CD workflows (GitHub Actions / Blacksmith)
```

## Updating Upstream Helium (`core/`)

`core/` is tracked via `git subtree` from `helium-upstream` (`https://github.com/imputnet/helium.git`):

```sh
git fetch helium-upstream main
git subtree pull --prefix=core helium-upstream main --squash
```

## Building

Due to Chromium's ~100 GB disk requirement for full source + build outputs, CI builds are configured in `.github/workflows/build.yml` (GitHub Actions / Blacksmith).
For local macOS builds (requires ~100+ GB free disk space), see [platforms/macos/docs/building.md](platforms/macos/docs/building.md).
