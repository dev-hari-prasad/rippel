import { execFile } from 'node:child_process';
import fs from 'node:fs/promises';
import net from 'node:net';
import path from 'node:path';
import { promisify } from 'node:util';

const execFileAsync = promisify(execFile);

export interface WorktreeInfo {
  threadId: string;
  repoPath: string;
  worktreePath: string;
  branchName: string;
  devPort: number;
}

export interface CheckpointInfo {
  checkpointId: string;
  treeHash: string;
  createdAt: number;
  label?: string;
}

async function runGit(cwd: string, args: string[]): Promise<string> {
  const { stdout } = await execFileAsync('git', args, { cwd });
  return stdout.trim();
}

async function isPortFree(port: number): Promise<boolean> {
  return new Promise((resolve) => {
    const server = net.createServer();
    server.once('error', () => resolve(false));
    server.once('listening', () => {
      server.close(() => resolve(true));
    });
    server.listen(port, '127.0.0.1');
  });
}

/**
 * Manages isolated git worktrees (.ripple/worktrees/<thread-id>),
 * dynamic dev-server port allocation (4100..4199), and shadow-git checkpoints
 * for 1-click turn rollback.
 */
export class WorktreeManager {
  private readonly allocatedPorts = new Map<string, number>();
  private readonly checkpoints = new Map<string, CheckpointInfo[]>();
  private readonly minPort: number;
  private readonly maxPort: number;

  constructor(options: { minPort?: number; maxPort?: number } = {}) {
    this.minPort = options.minPort ?? 4100;
    this.maxPort = options.maxPort ?? 4199;
  }

  async allocatePort(threadId: string): Promise<number> {
    const existing = this.allocatedPorts.get(threadId);
    if (existing !== undefined) {
      return existing;
    }
    const used = new Set(this.allocatedPorts.values());
    for (let port = this.minPort; port <= this.maxPort; port += 1) {
      if (used.has(port)) continue;
      if (await isPortFree(port)) {
        this.allocatedPorts.set(threadId, port);
        return port;
      }
    }
    throw new Error(
      `No free dev ports available in range ${this.minPort}..${this.maxPort}`,
    );
  }

  releasePort(threadId: string): void {
    this.allocatedPorts.delete(threadId);
  }

  async createWorktree(
    repoPath: string,
    threadId: string,
  ): Promise<WorktreeInfo> {
    const safeId = threadId.replace(/[^a-zA-Z0-9_-]/g, '_');
    const worktreesRoot = path.join(repoPath, '.ripple', 'worktrees');
    const worktreePath = path.join(worktreesRoot, safeId);
    const branchName = `ripple/${safeId}`;
    const devPort = await this.allocatePort(threadId);

    await fs.mkdir(worktreesRoot, { recursive: true });

    try {
      await fs.access(worktreePath);
      return { threadId, repoPath, worktreePath, branchName, devPort };
    } catch {
      // Create new worktree
    }

    try {
      await runGit(repoPath, [
        'worktree',
        'add',
        '-b',
        branchName,
        worktreePath,
      ]);
    } catch {
      // Branch might already exist; attach to it
      await runGit(repoPath, ['worktree', 'add', worktreePath, branchName]);
    }

    return { threadId, repoPath, worktreePath, branchName, devPort };
  }

  async removeWorktree(repoPath: string, threadId: string): Promise<void> {
    const safeId = threadId.replace(/[^a-zA-Z0-9_-]/g, '_');
    const worktreePath = path.join(repoPath, '.ripple', 'worktrees', safeId);
    this.releasePort(threadId);
    try {
      await runGit(repoPath, ['worktree', 'remove', '--force', worktreePath]);
    } catch {
      // Ignore if already removed
    }
  }

  /**
   * Captures a shadow-git tree snapshot of the working directory (including untracked files)
   * without touching the user's staged index or commit history.
   */
  async createCheckpoint(
    worktreePath: string,
    threadId: string,
    label?: string,
  ): Promise<CheckpointInfo> {
    const gitDir = await runGit(worktreePath, ['rev-parse', '--git-dir']);
    const resolvedGitDir = path.isAbsolute(gitDir)
      ? gitDir
      : path.join(worktreePath, gitDir);
    const shadowIndex = path.join(
      resolvedGitDir,
      `ripple-shadow-${threadId.replace(/[^a-zA-Z0-9_-]/g, '_')}.index`,
    );

    const env = { ...process.env, GIT_INDEX_FILE: shadowIndex };
    await execFileAsync('git', ['add', '-A'], { cwd: worktreePath, env });
    const { stdout: treeHashRaw } = await execFileAsync('git', ['write-tree'], {
      cwd: worktreePath,
      env,
    });
    const treeHash = treeHashRaw.trim();
    const checkpointId = `chk_${Date.now().toString(36)}_${treeHash.slice(0, 7)}`;
    const info: CheckpointInfo = {
      checkpointId,
      treeHash,
      createdAt: Date.now(),
      label,
    };

    const list = this.checkpoints.get(threadId) ?? [];
    list.push(info);
    this.checkpoints.set(threadId, list);
    return info;
  }

  async rollbackToCheckpoint(
    worktreePath: string,
    threadId: string,
    checkpointId: string,
  ): Promise<CheckpointInfo> {
    const list = this.checkpoints.get(threadId) ?? [];
    const target = list.find((c) => c.checkpointId === checkpointId);
    if (!target) {
      throw new Error(`Checkpoint not found: ${checkpointId}`);
    }

    await runGit(worktreePath, ['read-tree', '--reset', '-u', target.treeHash]);
    await runGit(worktreePath, ['clean', '-fd']);
    return target;
  }

  async getDiffSummary(worktreePath: string): Promise<string> {
    try {
      const stat = await runGit(worktreePath, ['diff', '--stat']);
      const untracked = await runGit(worktreePath, [
        'ls-files',
        '--others',
        '--exclude-standard',
      ]);
      const parts = [stat];
      if (untracked) {
        parts.push(`Untracked:\n${untracked}`);
      }
      return parts.filter(Boolean).join('\n') || 'No changes';
    } catch {
      return 'Diff unavailable';
    }
  }

  listCheckpoints(threadId: string): CheckpointInfo[] {
    return [...(this.checkpoints.get(threadId) ?? [])];
  }
}
