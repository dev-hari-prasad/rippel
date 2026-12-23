# Ripple Orchestrator (Go)

This is a single static Go binary that replaces the TypeScript sidecar in `../orchestrator/`. It keeps the HTTP/WebSocket API, env vars, ready line and on-disk formats (`~/.ripple/threads/*.jsonl`, `index.json`, `blink-policies.json`) wire-compatible, so `agent-ui/` and existing data work unchanged.

```bash
make verify    # go vet ./... && go test -race ./... && go build ./...
make release   # CGO_ENABLED=0 darwin/arm64 → bin/ripple-orchestrator-darwin-arm64
RIPPLE_ORCHESTRATOR=go npm run dev   # from repo root: Go sidecar + agent-ui
```

Requires Go ≥ 1.26 and the `git` CLI. The `sqlite3` CLI is needed only for History lookups and for reading Blink Vault metadata from `Login Data`.

## Launch contract

| Input | Meaning |
| --- | --- |
| `RIPPLE_HOME` / `-home` | base dir for threads, memory, skills, policies (default `~/.ripple`) |
| `RIPPLE_ORCHESTRATOR_PORT` / `-port` | RPC port (default `4280`; `0` = ephemeral) |
| `RIPPLE_DEV_TOKEN` | bearer token (default: random 24-byte base64url per launch) |
| `RIPPLE_LOGIN_DATA_PATH` | Chromium `Login Data` for Vault metadata (else in-memory dev backend) |
| `RIPPLE_REQUIRE_TOUCH_ID=1` | require Touch ID to unlock the Vault (macOS) |

On startup it prints `Ripple Orchestrator listening on http://<host>:<port> (token: <token>)` to stdout.

Exit codes:

- `0`: graceful shutdown on SIGINT/SIGTERM. Open WebSockets close, running turns are cancelled, and HTTP drains within 10 s.
- `1`: startup failure, such as the port being in use or an invalid port env var.
- `2`: bad flags.

## Layout

| Package | Ported from |
| --- | --- |
| `cmd/ripple-orchestrator` | `index.ts` entrypoint |
| `internal/orchestrator` | `startOrchestrator` turn pipeline |
| `internal/rpc` | `core/rpc-server.ts` |
| `internal/threads`, `internal/worktree` | `core/thread-store.ts`, `core/worktree-manager.ts` |
| `internal/providers` | `providers/provider-adapter.ts` |
| `internal/cdp` | `ripplewright/cdp-client.ts` |
| `internal/ripplewright` | `ripplewright/*` (the REPL runs on [goja](https://github.com/dop251/goja), a pure-Go JS engine, instead of `node:vm`) |
| `internal/vault` | `vault/*` |
| `internal/skills`, `internal/memory`, `internal/history`, `internal/cua` | same-named TS modules |
| `internal/types`, `internal/jsutil` | `types.ts` plus JS-compat helpers (ids, `JSON.stringify`, URL origins) |

## Native Agent Config API (`/agent/*`, Go-only)

> Note: These `/agent/*` routes are implemented only in `orchestrator-go` (the TypeScript `orchestrator/` has no `/agent/*` routes). All endpoints require the RPC bearer token (`Authorization: Bearer <token>`) and never return plaintext API keys or OAuth tokens.

| Method & Path | Body / Response |
| --- | --- |
| `GET /agent/presets` | `{ presets }` — built-in provider presets (Ripple, ChatGPT, OpenAI, OpenRouter, Groq, Together, DeepSeek, Mistral, Gemini, xAI, Ollama, LM Studio, OpenCode Go, custom) |
| `GET /agent/profiles` | `{ profiles, presets, default, approval, maxSteps, webFetchEnabled, parallelTools, customInstructions }` (`profiles[]` include `configured`, `hasKey`, `keyHint` like `…abcd`, never the key) |
| `POST /agent/profiles` | Upsert profile (`{ ...Profile, apiKey? }`); `apiKey` is written only to the macOS Keychain |
| `PATCH /agent/profiles/{id}` | Partial update of profile fields (`label`, `baseUrl`, `wire`, `model`, `contextWindow`, `reasoningEffort`, `temperature`, `clearTemperature`, `maxOutputTokens`, `headers`, `apiKey` — empty string removes key) |
| `DELETE /agent/profiles/{id}` | Remove profile and delete its Keychain secret |
| `POST /agent/profiles/{id}/default` | Set default profile |
| `GET /agent/profiles/{id}/models` | Call `{baseUrl}/models` with profile credentials/headers and return `{ models: string[] }` |
| `POST /agent/profiles/{id}/test` | Run a 1-token completion and return `{ ok, latencyMs, error? }` (any secret is scrubbed from `error`) |
| `POST /agent/profiles/{id}/login` | ChatGPT OAuth: returns `{ authorizeUrl }` |
| `POST /agent/profiles/{id}/logout` | Revoke/forget tokens |
| `PATCH /agent/settings` | Update `{ approval?, maxSteps?, webFetchEnabled?, parallelTools?, customInstructions? }` |
