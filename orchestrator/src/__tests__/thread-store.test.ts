import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { describe, expect, it } from 'vitest';
import { ThreadStore } from '../core/thread-store.js';

describe('ThreadStore (Append-only JSONL Tree Store)', () => {
  it('persists events and reconstructs branch paths via parentId', async () => {
    const tmpDir = await fs.mkdtemp(path.join(os.tmpdir(), 'ripple-thr-'));
    const store = new ThreadStore({ baseDir: tmpDir });

    const thread = await store.createThread({
      title: 'Fix login bug',
      repoPath: '/tmp/repo',
      provider: 'claude-code',
    });

    const e1 = await store.appendEvent({
      threadId: thread.threadId,
      parentId: null,
      type: 'turn.start',
      provider: 'claude-code',
      prompt: 'Check login',
    });

    const e2 = await store.appendEvent({
      threadId: thread.threadId,
      parentId: e1.id,
      type: 'message.delta',
      delta: 'Inspecting...',
    });

    // Branch from e1
    const e2Alt = await store.appendEvent({
      threadId: thread.threadId,
      parentId: e1.id,
      type: 'message.delta',
      delta: 'Alternative branch',
    });

    const branch = await store.getBranchPath(thread.threadId, e2Alt.id);
    expect(branch.map((e) => e.id)).toEqual([e1.id, e2Alt.id]);
    expect(branch.map((e) => e.id)).not.toContain(e2.id);

    const all = await store.getEvents(thread.threadId);
    expect(all).toHaveLength(3);
  });
});
