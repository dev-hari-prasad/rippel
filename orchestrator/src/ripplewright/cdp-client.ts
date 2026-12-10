import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { EventEmitter } from 'node:events';
import WebSocket from 'ws';

export interface CdpTransport {
  send<T = Record<string, unknown>>(
    method: string,
    params?: Record<string, unknown>,
    sessionId?: string,
    timeoutMs?: number,
  ): Promise<T>;
  getChildSessions?(): Array<{ sessionId: string; type: string; url: string }>;
  on(event: string, listener: (...args: unknown[]) => void): this;
  off(event: string, listener: (...args: unknown[]) => void): this;
  close(): Promise<void>;
}

export interface CdpConnectOptions {
  wsUrl?: string;
  socketPath?: string;
  tokenPath?: string;
  defaultTimeoutMs?: number;
}

interface PendingCall {
  resolve: (value: unknown) => void;
  reject: (reason: Error) => void;
  timer: NodeJS.Timeout;
  sessionId?: string;
}

/**
 * Multiplexed CDP client supporting both RippleLocalBridge (~/.ripple/bridge.sock +
 * ~/.ripple/bridge.token) and standard WebSocket CDP endpoints, with flatten: true
 * OOPIF session tracking, 10s timeouts, and target-crash abort handling.
 */
export class CdpClient extends EventEmitter implements CdpTransport {
  private ws?: WebSocket;
  private nextId = 1;
  private pending = new Map<number, PendingCall>();
  private readonly defaultTimeoutMs: number;
  readonly sessions = new Map<string, { targetId: string; type: string; url: string }>();

  constructor(options: { defaultTimeoutMs?: number } = {}) {
    super();
    this.defaultTimeoutMs = options.defaultTimeoutMs ?? 10_000;
  }

  getChildSessions(): Array<{ sessionId: string; type: string; url: string }> {
    const out: Array<{ sessionId: string; type: string; url: string }> = [];
    for (const [sessionId, info] of this.sessions.entries()) {
      if (info.type === 'iframe') {
        out.push({ sessionId, type: info.type, url: info.url });
      }
    }
    return out;
  }

  async connect(options: CdpConnectOptions = {}): Promise<void> {
    if (options.wsUrl) {
      await this.connectWebSocket(options.wsUrl);
    } else {
      const cryDir = path.join(os.homedir(), '.ripple');
      const socketPath = options.socketPath ?? path.join(cryDir, 'bridge.sock');
      const tokenPath = options.tokenPath ?? path.join(cryDir, 'bridge.token');
      const token = (await fs.readFile(tokenPath, 'utf8')).trim();
      const wsUrl = `ws+unix://${socketPath}:/devtools/browser`;
      await this.connectWebSocket(wsUrl, {
        Authorization: `Bearer ${token}`,
      });
    }

    this.on('Target.attachedToTarget', (payload: unknown) => {
      const p = payload as {
        sessionId: string;
        targetInfo: { targetId: string; type: string; url: string };
      };
      this.sessions.set(p.sessionId, {
        targetId: p.targetInfo.targetId,
        type: p.targetInfo.type,
        url: p.targetInfo.url,
      });
    });

    this.on('Target.detachedFromTarget', (payload: unknown) => {
      const p = payload as { sessionId: string };
      this.sessions.delete(p.sessionId);
      this.abortSessionCalls(p.sessionId, 'Target detached or navigated');
    });

    this.on('Inspector.targetCrashed', (payload: unknown) => {
      const p = payload as { sessionId?: string };
      this.abortSessionCalls(p.sessionId, 'Target crashed');
    });

    await this.send('Target.setAutoAttach', {
      autoAttach: true,
      waitForDebuggerOnStart: false,
      flatten: true,
    });
  }

  private connectWebSocket(
    url: string,
    headers?: Record<string, string>,
  ): Promise<void> {
    return new Promise((resolve, reject) => {
      const ws = new WebSocket(url, { headers });
      this.ws = ws;

      ws.once('open', () => resolve());
      ws.once('error', (err) => reject(err));

      ws.on('message', (data) => {
        const msg = JSON.parse(data.toString('utf8')) as {
          id?: number;
          method?: string;
          params?: Record<string, unknown>;
          sessionId?: string;
          result?: unknown;
          error?: { code: number; message: string };
        };

        if (typeof msg.id === 'number') {
          const call = this.pending.get(msg.id);
          if (!call) return;
          this.pending.delete(msg.id);
          clearTimeout(call.timer);
          if (msg.error) {
            call.reject(new Error(`CDP ${msg.error.code}: ${msg.error.message}`));
          } else {
            call.resolve(msg.result ?? {});
          }
          return;
        }

        if (msg.method) {
          this.emit(msg.method, {
            ...(msg.params ?? {}),
            sessionId: msg.sessionId,
          });
        }
      });

      ws.on('close', () => {
        this.abortAllCalls('CDP connection closed');
      });
    });
  }

  private abortSessionCalls(sessionId: string | undefined, reason: string): void {
    for (const [id, call] of this.pending.entries()) {
      if (!sessionId || call.sessionId === sessionId) {
        clearTimeout(call.timer);
        this.pending.delete(id);
        call.reject(new Error(reason));
      }
    }
  }

  private abortAllCalls(reason: string): void {
    for (const [id, call] of this.pending.entries()) {
      clearTimeout(call.timer);
      this.pending.delete(id);
      call.reject(new Error(reason));
    }
  }

  send<T = Record<string, unknown>>(
    method: string,
    params: Record<string, unknown> = {},
    sessionId?: string,
    timeoutMs = this.defaultTimeoutMs,
  ): Promise<T> {
    if (!this.ws || this.ws.readyState !== WebSocket.OPEN) {
      return Promise.reject(new Error('CDP socket is not connected'));
    }

    const id = this.nextId++;
    const frame: Record<string, unknown> = { id, method, params };
    if (sessionId) {
      frame.sessionId = sessionId;
    }

    return new Promise<T>((resolve, reject) => {
      const timer = setTimeout(() => {
        this.pending.delete(id);
        reject(new Error(`CDP timeout after ${timeoutMs}ms: ${method}`));
      }, timeoutMs);

      this.pending.set(id, {
        resolve: resolve as (v: unknown) => void,
        reject,
        timer,
        sessionId,
      });

      this.ws!.send(JSON.stringify(frame));
    });
  }

  async close(): Promise<void> {
    this.abortAllCalls('CDP client closed');
    if (this.ws) {
      const ws = this.ws;
      this.ws = undefined;
      await new Promise<void>((resolve) => {
        ws.once('close', () => resolve());
        ws.close();
      });
    }
  }
}
