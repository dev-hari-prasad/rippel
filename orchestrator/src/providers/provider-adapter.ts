import { spawn } from 'node:child_process';
import { promisify } from 'node:util';
import { execFile } from 'node:child_process';
import type { NewAgentEvent, ProviderId } from '../types.js';

const execFileAsync = promisify(execFile);

export interface ProviderAuthStatus {
  provider: ProviderId;
  installed: boolean;
  authenticated: boolean;
  detail: string;
}

export interface ProviderRunInput {
  threadId: string;
  parentId: string | null;
  prompt: string;
  cwd: string;
  model?: string;
  systemContext?: string;
  onEvent: (event: NewAgentEvent) => Promise<void> | void;
  signal?: AbortSignal;
}

export interface ProviderAdapter {
  readonly id: ProviderId;
  readonly displayName: string;
  checkAuth(): Promise<ProviderAuthStatus>;
  runTurn(input: ProviderRunInput): Promise<void>;
}

async function commandExists(cmd: string): Promise<boolean> {
  try {
    await execFileAsync('which', [cmd]);
    return true;
  } catch {
    return false;
  }
}

/**
 * Base CLI-backed adapter that normalizes stdout/JSON-lines streams into
 * canonical AgentEvents. Each concrete adapter targets its BYOS binary/SDK.
 */
abstract class CliProviderAdapter implements ProviderAdapter {
  abstract readonly id: ProviderId;
  abstract readonly displayName: string;
  protected abstract readonly binary: string;
  protected abstract buildArgs(input: ProviderRunInput): string[];

  async checkAuth(): Promise<ProviderAuthStatus> {
    const installed = await commandExists(this.binary);
    return {
      provider: this.id,
      installed,
      authenticated: installed,
      detail: installed
        ? `${this.binary} found in PATH`
        : `${this.binary} not installed`,
    };
  }

  async runTurn(input: ProviderRunInput): Promise<void> {
    const args = this.buildArgs(input);
    await new Promise<void>((resolve, reject) => {
      const child = spawn(this.binary, args, {
        cwd: input.cwd,
        stdio: ['pipe', 'pipe', 'pipe'],
        env: { ...process.env },
      });

      const onAbort = () => child.kill('SIGTERM');
      input.signal?.addEventListener('abort', onAbort, { once: true });

      let stdoutBuf = '';
      const handleLine = (line: string) => {
        const trimmed = line.trim();
        if (!trimmed) return;
        if (trimmed.startsWith('{')) {
          try {
            const parsed = JSON.parse(trimmed) as Record<string, unknown>;
            const delta =
              typeof parsed.delta === 'string'
                ? parsed.delta
                : typeof parsed.text === 'string'
                  ? parsed.text
                  : typeof parsed.content === 'string'
                    ? parsed.content
                    : undefined;
            if (parsed.type === 'thinking' && delta) {
              void input.onEvent({
                threadId: input.threadId,
                parentId: input.parentId,
                type: 'thinking',
                delta,
              });
              return;
            }
            if (delta) {
              void input.onEvent({
                threadId: input.threadId,
                parentId: input.parentId,
                type: 'message.delta',
                delta,
              });
              return;
            }
          } catch {
            // Fall through to plain text delta
          }
        }
        void input.onEvent({
          threadId: input.threadId,
          parentId: input.parentId,
          type: 'message.delta',
          delta: `${line}\n`,
        });
      };

      child.stdout.on('data', (chunk: Buffer) => {
        stdoutBuf += chunk.toString('utf8');
        const lines = stdoutBuf.split('\n');
        stdoutBuf = lines.pop() ?? '';
        for (const line of lines) {
          handleLine(line);
        }
      });

      child.stderr.on('data', (chunk: Buffer) => {
        const text = chunk.toString('utf8');
        void input.onEvent({
          threadId: input.threadId,
          parentId: input.parentId,
          type: 'thinking',
          delta: text,
        });
      });

      child.on('error', (err) => {
        input.signal?.removeEventListener('abort', onAbort);
        reject(err);
      });

      child.on('close', (code) => {
        if (stdoutBuf.trim()) handleLine(stdoutBuf);
        input.signal?.removeEventListener('abort', onAbort);
        if (code === 0 || code === null) {
          resolve();
        } else {
          reject(new Error(`${this.displayName} exited with code ${code}`));
        }
      });

      child.stdin.end();
    });
  }
}

export class ClaudeCodeAdapter extends CliProviderAdapter {
  readonly id: ProviderId = 'claude-code';
  readonly displayName = 'Claude Code';
  protected readonly binary = 'claude';

  protected buildArgs(input: ProviderRunInput): string[] {
    const args = ['-p', input.prompt, '--output-format', 'stream-json'];
    if (input.model) args.push('--model', input.model);
    if (input.systemContext) args.push('--append-system-prompt', input.systemContext);
    return args;
  }
}

export class OpenCodeAdapter extends CliProviderAdapter {
  readonly id: ProviderId = 'opencode';
  readonly displayName = 'OpenCode';
  protected readonly binary = 'opencode';

  protected buildArgs(input: ProviderRunInput): string[] {
    const args = ['run', input.prompt];
    if (input.model) args.push('--model', input.model);
    return args;
  }
}

export class CodexAdapter extends CliProviderAdapter {
  readonly id: ProviderId = 'codex';
  readonly displayName = 'Codex';
  protected readonly binary = 'codex';

  protected buildArgs(input: ProviderRunInput): string[] {
    const args = ['exec', input.prompt];
    if (input.model) args.push('--model', input.model);
    return args;
  }
}

export class AntigravityAdapter extends CliProviderAdapter {
  readonly id: ProviderId = 'antigravity';
  readonly displayName = 'Antigravity';
  protected readonly binary = 'agy';

  protected buildArgs(input: ProviderRunInput): string[] {
    const args = ['--prompt', input.prompt];
    if (input.model) args.push('--model', input.model);
    return args;
  }
}

export class ProviderRegistry {
  private readonly adapters = new Map<ProviderId, ProviderAdapter>();

  constructor(custom?: ProviderAdapter[]) {
    const defaults: ProviderAdapter[] = custom ?? [
      new ClaudeCodeAdapter(),
      new OpenCodeAdapter(),
      new CodexAdapter(),
      new AntigravityAdapter(),
    ];
    for (const adapter of defaults) {
      this.adapters.set(adapter.id, adapter);
    }
  }

  get(id: ProviderId): ProviderAdapter {
    const adapter = this.adapters.get(id);
    if (!adapter) {
      throw new Error(`Unknown provider: ${id}`);
    }
    return adapter;
  }

  list(): ProviderAdapter[] {
    return Array.from(this.adapters.values());
  }

  async checkAllAuth(): Promise<ProviderAuthStatus[]> {
    return Promise.all(this.list().map((a) => a.checkAuth()));
  }
}
