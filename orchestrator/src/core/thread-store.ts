import fs from 'node:fs/promises';
import path from 'node:path';
import os from 'node:os';
import { randomUUID } from 'node:crypto';
import type { AgentEvent, NewAgentEvent, ProviderId, ThreadMetadata } from '../types.js';

export interface ThreadStoreOptions {
  baseDir?: string;
}

/**
 * Append-only JSONL tree store for Ripple Browser agent threads.
 * Every event is linked via `parentId` so branches and rollbacks preserve history.
 */
export class ThreadStore {
  private readonly baseDir: string;
  private readonly threadsDir: string;
  private readonly indexPath: string;
  private threads = new Map<string, ThreadMetadata>();
  private initialized = false;

  constructor(options: ThreadStoreOptions = {}) {
    this.baseDir = options.baseDir ?? path.join(os.homedir(), '.ripple');
    this.threadsDir = path.join(this.baseDir, 'threads');
    this.indexPath = path.join(this.threadsDir, 'index.json');
  }

  async init(): Promise<void> {
    if (this.initialized) return;
    await fs.mkdir(this.threadsDir, { recursive: true });
    try {
      const raw = await fs.readFile(this.indexPath, 'utf8');
      const parsed = JSON.parse(raw) as ThreadMetadata[];
      for (const item of parsed) {
        this.threads.set(item.threadId, item);
      }
    } catch (err) {
      if ((err as NodeJS.ErrnoException).code !== 'ENOENT') {
        throw err;
      }
    }
    this.initialized = true;
  }

  private threadFile(threadId: string): string {
    const safeId = threadId.replace(/[^a-zA-Z0-9_-]/g, '_');
    return path.join(this.threadsDir, `${safeId}.jsonl`);
  }

  private async saveIndex(): Promise<void> {
    const items = Array.from(this.threads.values()).sort(
      (a, b) => b.updatedAt - a.updatedAt,
    );
    await fs.writeFile(this.indexPath, JSON.stringify(items, null, 2), 'utf8');
  }

  async createThread(params: {
    title: string;
    repoPath: string;
    provider: ProviderId;
    model?: string;
    containerId?: string;
    worktreePath?: string;
    devPort?: number;
    threadId?: string;
  }): Promise<ThreadMetadata> {
    await this.init();
    const now = Date.now();
    const threadId = params.threadId ?? `thr_${randomUUID().slice(0, 8)}`;
    const metadata: ThreadMetadata = {
      threadId,
      title: params.title,
      repoPath: params.repoPath,
      worktreePath: params.worktreePath,
      devPort: params.devPort,
      containerId: params.containerId ?? `ripple-${threadId}`,
      provider: params.provider,
      model: params.model,
      createdAt: now,
      updatedAt: now,
    };
    this.threads.set(threadId, metadata);
    await this.saveIndex();
    await fs.writeFile(this.threadFile(threadId), '', { flag: 'a' });
    return metadata;
  }

  async updateThread(
    threadId: string,
    patch: Partial<Omit<ThreadMetadata, 'threadId' | 'createdAt'>>,
  ): Promise<ThreadMetadata> {
    await this.init();
    const existing = this.threads.get(threadId);
    if (!existing) {
      throw new Error(`Thread not found: ${threadId}`);
    }
    const updated: ThreadMetadata = {
      ...existing,
      ...patch,
      updatedAt: Date.now(),
    };
    this.threads.set(threadId, updated);
    await this.saveIndex();
    return updated;
  }

  async getThread(threadId: string): Promise<ThreadMetadata | undefined> {
    await this.init();
    return this.threads.get(threadId);
  }

  async listThreads(): Promise<ThreadMetadata[]> {
    await this.init();
    return Array.from(this.threads.values()).sort(
      (a, b) => b.updatedAt - a.updatedAt,
    );
  }

  async appendEvent(event: NewAgentEvent): Promise<AgentEvent> {
    await this.init();
    const full = {
      ...event,
      id: event.id ?? `evt_${randomUUID().slice(0, 12)}`,
      timestamp: event.timestamp ?? Date.now(),
    } as AgentEvent;

    await fs.appendFile(
      this.threadFile(full.threadId),
      `${JSON.stringify(full)}\n`,
      'utf8',
    );

    const thread = this.threads.get(full.threadId);
    if (thread) {
      thread.updatedAt = full.timestamp;
      await this.saveIndex();
    }
    return full;
  }

  async getEvents(threadId: string): Promise<AgentEvent[]> {
    await this.init();
    try {
      const raw = await fs.readFile(this.threadFile(threadId), 'utf8');
      const events: AgentEvent[] = [];
      for (const line of raw.split('\n')) {
        const trimmed = line.trim();
        if (!trimmed) continue;
        events.push(JSON.parse(trimmed) as AgentEvent);
      }
      return events;
    } catch (err) {
      if ((err as NodeJS.ErrnoException).code === 'ENOENT') {
        return [];
      }
      throw err;
    }
  }

  /**
   * Reconstructs the linear path from root to `leafEventId` via `parentId` links.
   */
  async getBranchPath(
    threadId: string,
    leafEventId: string,
  ): Promise<AgentEvent[]> {
    const events = await this.getEvents(threadId);
    const byId = new Map<string, AgentEvent>(events.map((e) => [e.id, e]));
    const pathOut: AgentEvent[] = [];
    let current = byId.get(leafEventId);
    const seen = new Set<string>();
    while (current && !seen.has(current.id)) {
      seen.add(current.id);
      pathOut.push(current);
      current = current.parentId ? byId.get(current.parentId) : undefined;
    }
    return pathOut.reverse();
  }
}
