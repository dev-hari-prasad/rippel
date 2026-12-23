import { mkdir, rename, writeFile } from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { RpcServer } from './core/rpc-server.js';
import { ThreadStore } from './core/thread-store.js';
import { WorktreeManager } from './core/worktree-manager.js';
import { MarkdownMemory } from './memory/markdown-memory.js';
import { ProviderRegistry } from './providers/provider-adapter.js';
import { SkillsRunner } from './skills/skills-runner.js';
import type { NewAgentEvent, ProviderId } from './types.js';
import {
  ChromiumLoginDataBackend,
  InMemoryPasswordBackend,
} from './vault/password-store-backend.js';
import { VaultStore } from './vault/vault-store.js';

export interface OrchestratorDaemonOptions {
  port?: number;
  host?: string;
  baseDir?: string;
  token?: string;
}

export async function startOrchestrator(
  options: OrchestratorDaemonOptions = {},
) {
  const baseDir = options.baseDir ?? process.env.RIPPLE_HOME;
  const threadStore = new ThreadStore({ baseDir });
  const worktreeManager = new WorktreeManager();
  const providers = new ProviderRegistry();
  const memory = new MarkdownMemory(
    baseDir ? path.join(baseDir, 'memory') : undefined,
  );
  const skills = new SkillsRunner(
    baseDir ? path.join(baseDir, 'skills') : undefined,
  );
  const passwordBackend = process.env.RIPPLE_LOGIN_DATA_PATH
    ? new ChromiumLoginDataBackend(process.env.RIPPLE_LOGIN_DATA_PATH)
    : new InMemoryPasswordBackend();
  const vaultStore = new VaultStore({
    policyPath: baseDir
      ? path.join(baseDir, 'blink-policies.json')
      : undefined,
    backend: passwordBackend,
  });
  const activeControllers = new Map<string, AbortController>();

  const rpc = new RpcServer({
    port: options.port ?? Number(process.env.RIPPLE_ORCHESTRATOR_PORT ?? 4280),
    host: options.host ?? '127.0.0.1',
    token: options.token ?? process.env.RIPPLE_DEV_TOKEN,
    threadStore,
    worktreeManager,
    vaultStore,
    providers,
    skillsRunner: skills,
    onStartTurn: async ({ threadId, prompt, provider, model }) => {
      const thread = await threadStore.getThread(threadId);
      if (!thread) throw new Error(`Thread not found: ${threadId}`);

      const chosenProvider: ProviderId = provider ?? thread.provider;
      const adapter = providers.get(chosenProvider);
      const cwd = thread.worktreePath ?? thread.repoPath;

      const checkpoint = await worktreeManager
        .createCheckpoint(cwd, threadId, 'pre-turn')
        .catch(() => undefined);

      const events = await threadStore.getEvents(threadId);
      let lastEventId: string | null =
        events.length > 0 ? events[events.length - 1].id : null;

      const emit = async (evt: NewAgentEvent) => {
        const saved = await threadStore.appendEvent({
          ...evt,
          parentId: evt.parentId ?? lastEventId,
        });
        lastEventId = saved.id;
        rpc.broadcastEvent(saved);
        return saved;
      };

      const { prompt: resolvedPrompt } = await skills.resolveSlashCommand(
        prompt,
        cwd,
      );
      const memFiles = await memory.loadAll(cwd);
      const systemContext = memory.formatForPrompt(memFiles);

      await emit({
        threadId,
        parentId: lastEventId,
        type: 'turn.start',
        provider: chosenProvider,
        model: model ?? thread.model,
        prompt: resolvedPrompt,
        checkpointId: checkpoint?.checkpointId,
      });

      const controller = new AbortController();
      activeControllers.set(threadId, controller);

      try {
        await adapter.runTurn({
          threadId,
          parentId: lastEventId,
          prompt: resolvedPrompt,
          cwd,
          model: model ?? thread.model,
          systemContext,
          onEvent: async (evt) => {
            await emit(evt);
          },
          signal: controller.signal,
        });

        const diffSummary = await worktreeManager.getDiffSummary(cwd);
        await emit({
          threadId,
          parentId: lastEventId,
          type: 'turn.completed',
          diffSummary,
        });
      } catch (err) {
        await emit({
          threadId,
          parentId: lastEventId,
          type: 'turn.completed',
          error: err instanceof Error ? err.message : String(err),
        });
      } finally {
        activeControllers.delete(threadId);
      }
    },
    onPauseThread: async (threadId) => {
      activeControllers.get(threadId)?.abort();
    },
    onResumeThread: async (_threadId) => {
      // Ready for next turn in the exact same session/worktree
    },
  });

  const info = await rpc.start();
  // Same as the Go daemon: an owner-only file the browser's
  // ripple://settings/ai page reads to reach this daemon.
  const connDir = baseDir ?? path.join(os.homedir(), '.ripple');
  try {
    await mkdir(connDir, { recursive: true, mode: 0o700 });
    const connFile = path.join(connDir, 'orchestrator.json');
    await writeFile(
      `${connFile}.tmp`,
      JSON.stringify({
        url: `http://${info.host}:${info.port}`,
        token: info.token,
        pid: process.pid,
      }),
      { mode: 0o600 },
    );
    await rename(`${connFile}.tmp`, connFile);
  } catch (err) {
    console.warn('Could not write orchestrator.json:', err);
  }
  return { rpc, threadStore, worktreeManager, vaultStore, providers, info };
}

if (
  process.argv[1] &&
  import.meta.url === pathToFileURL(process.argv[1]).href
) {
  const { info } = await startOrchestrator();
  console.log(
    `Ripple Orchestrator listening on http://${info.host}:${info.port} (token: ${info.token})`,
  );
}
