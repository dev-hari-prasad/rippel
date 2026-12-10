# 06.1 — OpenHands: EventStream & Decoupled Sandbox Runtime

**OpenHands** (formerly OpenDevin) demonstrates how to scale an agent harness cleanly across UI, persistence, and execution using an **event-sourced architecture**.

---

## 1. The EventStream (Immutable Pub/Sub Backbone)

Every interaction in OpenHands flows through an append-only **EventStream**:
- **Actors:** User UI, Agent Controller, Runtime Executor, and Replay/Eval viewers all subscribe to the same stream.
- **`ActionEvent`:** Emitted by the agent (`CmdRunAction`, `FileEditAction`, `BrowseInteractiveAction`).
- **`ObservationEvent`:** Emitted by the runtime (`CmdOutputObservation`, `FileReadObservation`, `BrowserOutputObservation`).

### Why Event Sourcing Beats Ad-Hoc Callbacks
1. **Deterministic Replay & Debugging:** You can replay any failed run offline or fork from event `#42` without re-running the LLM for steps `1..41`.
2. **Multi-Surface Sync:** Both Ripple Browser's side panel (`agent-ui/`) and a CLI watcher (`ripple tail`) stay 100% in sync by subscribing to the same event stream.
3. **Clean Audit Trail:** Security/approval checks inspect `ActionEvent` before dispatch and attach `ApprovalEvent` / `RejectionEvent` inline.

---

## 2. The Action Execution Server Pattern

Inside OpenHands's sandbox runs a persistent HTTP server (`action_execution_server.py`) hosting three long-lived runtimes:
1. **Persistent Bash Session** (keeps `cwd`, env vars, and virtualenvs alive across turns).
2. **Persistent REPL / IPython Kernel** (allows stateful Python variables across turns).
3. **Persistent Browser (`BrowserEnv`)** (keeps tabs, cookies, and storage warm).

### Lesson for Ripple Browser
Notice how **both OpenHands and Aside** converge on **persistent stateful REPL + persistent bash + persistent browser**, rather than spawning cold processes on every tool call. In Ripple Browser, `orchestrator/` plays the role of the Action Execution Server (minus Docker overhead, using lightweight **Git worktrees + Helium Containers + macOS sandbox**).
