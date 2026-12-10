# 05.3 — Normalizing Claude Code, OpenCode, Codex & Antigravity Behind One Central Layer

Ripple Browser's core product thesis is **Bring Your Own Subscription (BYOS)**: users bring **Claude Code**, **OpenCode**, **Codex**, and **Antigravity**, and `orchestrator/` unifies them behind one browser workspace.

---

## 1. Official SDK & Protocol Matrix

| Provider | Official SDK / Wire Protocol | Auth Mechanism (BYOS) | Browser Tool Attachment |
| :--- | :--- | :--- | :--- |
| **Claude Code** | `@anthropic-ai/claude-agent-sdk` (`query()`, `stream-json` JSONL) | Local `claude auth login` (Pro/Max/Team/Enterprise) | `createSdkMcpServer()` (`Browser MCP`) + `bash` access to `ripplewright` REPL |
| **OpenCode** | `@opencode-ai/sdk` (`createOpencode()` / `createOpencodeClient()`, `HTTP + SSE` via `client.event.subscribe()`) | Local OpenCode provider config (multi-model/BYOK/sub) | OpenCode MCP config + `bash` access to `ripplewright` REPL |
| **Codex** | `@openai/codex-sdk` (`startThread()`) or `codex app-server` (`JSON-RPC 2.0` over stdio/WS) | Local `codex login` (ChatGPT Plus/Pro/Team) | Codex MCP (`Browser MCP`) + `codex app-server` bidirectional approval loop |
| **Antigravity** | `google-antigravity` Python SDK (`Agent`, `LocalAgentConfig`, async token/thought/tool streams) or `agy` CLI | Local Google Antigravity auth | MCP config (`Browser MCP`) + `run_command` access to `ripplewright` REPL |

---

## 2. The Canonical `ProviderAdapter` Contract (`orchestrator/`)

Every provider adapter implements one minimal TypeScript interface:

```ts
export interface ProviderAdapter {
  readonly id: 'claude-code' | 'opencode' | 'codex' | 'antigravity';
  startSession(opts: { threadId: string; cwd: string; containerId: string }): Promise<SessionHandle>;
  sendTurn(handle: SessionHandle, input: { prompt: string; attachments?: Attachment[] }): AsyncIterable<AgentEvent>;
  steer(handle: SessionHandle, signal: SteeringSignal): Promise<void>;
  respondToApproval(handle: SessionHandle, approvalId: string, decision: 'allow' | 'deny'): Promise<void>;
  abort(handle: SessionHandle): Promise<void>;
}
```

### Unified `AgentEvent` Union
1. `session.status` (`idle` | `running` | `waiting_approval` | `waiting_human` | `error`)
2. `message.delta` (`text` | `thinking`)
3. `tool.call` (`name`, `input`, `summary`)
4. `tool.approval_required` (`approvalId`, `riskClass`, `preview`)
5. `tool.result` (`output`, `artifactPath?`, `effect?`)
6. `browser.signal` (`popup` | `download` | `dialog` | `mfa_detected`)
7. `turn.completed` (`gitDiffSummary`, `tokenUsage?`)

---

## 3. Feeding the Same Harness to All 4 Agents

- **Zero duplicate browser logic:** Instead of writing 4 separate browser extensions or 4 separate CDP wrappers, all 4 adapters point at the **same `Ripplewright` CLI/REPL + minimal `Browser MCP`** bound to the thread's Helium Container!
- **Shared `Session Router`:** Handles `git worktree` isolation, JSONL tree history, `Final confirm` gating, and WebSocket broadcast to `agent-ui/`.
- **Note on Antigravity SDK:** Since `google-antigravity` is Python-native (`pip install google-antigravity`), run the Antigravity adapter as a lightweight Python child worker speaking JSON-lines over stdio to the TypeScript `orchestrator/` (mirroring `cua-driver`'s `createPrivateWorker` pipe pattern).
