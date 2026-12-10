import http from 'node:http';
import { randomBytes, timingSafeEqual } from 'node:crypto';
import { WebSocketServer, type WebSocket } from 'ws';
import type { AgentEvent, ApprovalDecision, ProviderId } from '../types.js';
import type { ProviderRegistry } from '../providers/provider-adapter.js';
import type { SkillsRunner } from '../skills/skills-runner.js';
import type {
  VaultAccessPolicy,
  VaultItemSecret,
  VaultItemType,
  VaultStore,
} from '../vault/vault-store.js';
import type { ThreadStore } from './thread-store.js';
import type { WorktreeManager } from './worktree-manager.js';

export interface RpcServerOptions {
  port?: number;
  host?: string;
  token?: string;
  threadStore: ThreadStore;
  worktreeManager: WorktreeManager;
  vaultStore?: VaultStore;
  providers?: ProviderRegistry;
  skillsRunner?: SkillsRunner;
  onStartTurn?: (params: {
    threadId: string;
    prompt: string;
    provider?: ProviderId;
    model?: string;
    finalConfirm?: boolean;
  }) => Promise<void>;
  onPauseThread?: (threadId: string) => Promise<void>;
  onResumeThread?: (threadId: string) => Promise<void>;
}

interface PendingApproval {
  approvalId: string;
  resolve: (decision: ApprovalDecision) => void;
}

/**
 * Token-authenticated HTTP + WebSocket RPC Server bound to 127.0.0.1
 * for `agent-ui/` and `ripple` CLI clients.
 */
export class RpcServer {
  private readonly host: string;
  private readonly requestedPort: number;
  readonly token: string;
  private readonly threadStore: ThreadStore;
  private readonly worktreeManager: WorktreeManager;
  private readonly vaultStore?: VaultStore;
  private readonly providers?: ProviderRegistry;
  private readonly skillsRunner?: SkillsRunner;
  private readonly onStartTurn?: RpcServerOptions['onStartTurn'];
  private readonly onPauseThread?: RpcServerOptions['onPauseThread'];
  private readonly onResumeThread?: RpcServerOptions['onResumeThread'];

  private server?: http.Server;
  private wss?: WebSocketServer;
  private clients = new Set<WebSocket>();
  private pendingApprovals = new Map<string, PendingApproval>();
  private boundPort = 0;

  constructor(options: RpcServerOptions) {
    this.host = options.host ?? '127.0.0.1';
    this.requestedPort = options.port ?? 4280;
    this.token = options.token ?? randomBytes(24).toString('base64url');
    this.threadStore = options.threadStore;
    this.worktreeManager = options.worktreeManager;
    this.vaultStore = options.vaultStore;
    this.providers = options.providers;
    this.skillsRunner = options.skillsRunner;
    this.onStartTurn = options.onStartTurn;
    this.onPauseThread = options.onPauseThread;
    this.onResumeThread = options.onResumeThread;
  }

  get port(): number {
    return this.boundPort;
  }

  private verifyBearer(headerValue: string | undefined): boolean {
    if (!headerValue?.startsWith('Bearer ')) return false;
    const candidate = headerValue.slice('Bearer '.length).trim();
    const a = Buffer.from(candidate);
    const b = Buffer.from(this.token);
    if (a.length !== b.length) return false;
    return timingSafeEqual(a, b);
  }

  broadcastEvent(event: AgentEvent): void {
    const payload = JSON.stringify({ type: 'agent.event', event });
    for (const ws of this.clients) {
      if (ws.readyState === ws.OPEN) {
        ws.send(payload);
      }
    }
  }

  requestApproval(approvalId: string): Promise<ApprovalDecision> {
    return new Promise((resolve) => {
      this.pendingApprovals.set(approvalId, { approvalId, resolve });
    });
  }

  resolveApproval(decision: ApprovalDecision): boolean {
    const pending = this.pendingApprovals.get(decision.approvalId);
    if (!pending) return false;
    this.pendingApprovals.delete(decision.approvalId);
    pending.resolve(decision);
    return true;
  }

  async start(): Promise<{ host: string; port: number; token: string }> {
    await this.threadStore.init();

    this.server = http.createServer(async (req, res) => {
      // Allow local WebUI CORS
      res.setHeader('Access-Control-Allow-Origin', '*');
      res.setHeader(
        'Access-Control-Allow-Headers',
        'Authorization, Content-Type',
      );
      res.setHeader(
        'Access-Control-Allow-Methods',
        'GET, POST, PATCH, DELETE, OPTIONS',
      );

      if (req.method === 'OPTIONS') {
        res.writeHead(204);
        res.end();
        return;
      }

      if (!this.verifyBearer(req.headers.authorization)) {
        res.writeHead(401, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({ error: 'Unauthorized' }));
        return;
      }

      const url = new URL(req.url ?? '/', `http://${this.host}`);
      try {
        await this.handleHttp(req, res, url);
      } catch (err) {
        res.writeHead(500, { 'Content-Type': 'application/json' });
        res.end(
          JSON.stringify({
            error: err instanceof Error ? err.message : String(err),
          }),
        );
      }
    });

    this.wss = new WebSocketServer({ noServer: true });
    this.server.on('upgrade', (req, socket, head) => {
      const url = new URL(req.url ?? '/', `http://${this.host}`);
      const tokenParam = url.searchParams.get('token');
      const authOk =
        this.verifyBearer(req.headers.authorization) ||
        (tokenParam !== null && this.verifyBearer(`Bearer ${tokenParam}`));
      if (!authOk) {
        socket.write('HTTP/1.1 401 Unauthorized\r\n\r\n');
        socket.destroy();
        return;
      }
      this.wss?.handleUpgrade(req, socket, head, (ws) => {
        this.clients.add(ws);
        ws.on('close', () => this.clients.delete(ws));
      });
    });

    await new Promise<void>((resolve) => {
      this.server!.listen(this.requestedPort, this.host, () => {
        const addr = this.server!.address();
        if (addr && typeof addr === 'object') {
          this.boundPort = addr.port;
        }
        resolve();
      });
    });

    return { host: this.host, port: this.boundPort, token: this.token };
  }

  async stop(): Promise<void> {
    for (const ws of this.clients) {
      ws.close();
    }
    this.clients.clear();
    await new Promise<void>((resolve) => {
      if (!this.server) return resolve();
      this.server.close(() => resolve());
    });
  }

  private async readJson(req: http.IncomingMessage): Promise<Record<string, unknown>> {
    const chunks: Buffer[] = [];
    for await (const chunk of req) {
      chunks.push(Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk));
    }
    const raw = Buffer.concat(chunks).toString('utf8').trim();
    return raw ? (JSON.parse(raw) as Record<string, unknown>) : {};
  }

  private sendJson(
    res: http.ServerResponse,
    status: number,
    data: unknown,
  ): void {
    res.writeHead(status, { 'Content-Type': 'application/json' });
    res.end(JSON.stringify(data));
  }

  private async handleHttp(
    req: http.IncomingMessage,
    res: http.ServerResponse,
    url: URL,
  ): Promise<void> {
    if (req.method === 'GET' && url.pathname === '/health') {
      return this.sendJson(res, 200, { ok: true, port: this.boundPort });
    }

    if (req.method === 'GET' && url.pathname === '/providers/auth') {
      const statuses = this.providers
        ? await this.providers.checkAllAuth()
        : [];
      return this.sendJson(res, 200, { providers: statuses });
    }

    if (req.method === 'GET' && url.pathname === '/skills') {
      const repoPath = url.searchParams.get('repoPath') ?? undefined;
      const skills = this.skillsRunner
        ? await this.skillsRunner.listSkills(repoPath)
        : [];
      return this.sendJson(res, 200, { skills });
    }

    if (req.method === 'GET' && url.pathname === '/vault/status') {
      return this.sendJson(res, 200, {
        available: Boolean(this.vaultStore),
        unlocked: this.vaultStore?.isUnlocked() ?? false,
      });
    }

    if (req.method === 'POST' && url.pathname === '/vault/unlock') {
      if (!this.vaultStore) {
        return this.sendJson(res, 501, { error: 'Vault not configured' });
      }
      const unlocked = await this.vaultStore.unlock(
        'Unlock Ripple Browser Vault',
      );
      return this.sendJson(res, unlocked ? 200 : 403, { unlocked });
    }

    if (req.method === 'POST' && url.pathname === '/vault/lock') {
      this.vaultStore?.lock();
      return this.sendJson(res, 200, { unlocked: false });
    }

    if (req.method === 'GET' && url.pathname === '/vault/items') {
      if (!this.vaultStore) {
        return this.sendJson(res, 501, { error: 'Vault not configured' });
      }
      const origin = url.searchParams.get('origin');
      const items = origin
        ? await this.vaultStore.listForOrigin(origin)
        : await this.vaultStore.listAllMetadata();
      return this.sendJson(res, 200, {
        unlocked: this.vaultStore.isUnlocked(),
        items,
      });
    }

    if (req.method === 'POST' && url.pathname === '/vault/items') {
      if (!this.vaultStore) {
        return this.sendJson(res, 501, { error: 'Vault not configured' });
      }
      const body = await this.readJson(req);
      const item = await this.vaultStore.addItem({
        type: (body.type as VaultItemType) ?? 'login',
        label: String(body.label ?? 'Untitled'),
        allowedOrigin: String(body.allowedOrigin ?? 'https://localhost'),
        policy: body.policy as VaultAccessPolicy | undefined,
        usernameHint: body.usernameHint ? String(body.usernameHint) : undefined,
        secret: (body.secret as VaultItemSecret) ?? {},
      });
      return this.sendJson(res, 201, { item });
    }

    const vaultPolicyMatch = url.pathname.match(
      /^\/vault\/items\/([^/]+)\/policy$/,
    );
    if (req.method === 'PATCH' && vaultPolicyMatch) {
      if (!this.vaultStore) {
        return this.sendJson(res, 501, { error: 'Vault not configured' });
      }
      const itemId = decodeURIComponent(vaultPolicyMatch[1]);
      const body = await this.readJson(req);
      const item = await this.vaultStore.updatePolicy(
        itemId,
        body.policy as VaultAccessPolicy,
      );
      return this.sendJson(res, 200, { item });
    }

    const vaultDeleteMatch = url.pathname.match(/^\/vault\/items\/([^/]+)$/);
    if (req.method === 'DELETE' && vaultDeleteMatch) {
      if (!this.vaultStore) {
        return this.sendJson(res, 501, { error: 'Vault not configured' });
      }
      const itemId = decodeURIComponent(vaultDeleteMatch[1]);
      const deleted = await this.vaultStore.deleteItem(itemId);
      return this.sendJson(res, deleted ? 200 : 404, { ok: deleted });
    }

    if (req.method === 'GET' && url.pathname === '/threads') {
      const threads = await this.threadStore.listThreads();
      return this.sendJson(res, 200, { threads });
    }

    if (req.method === 'POST' && url.pathname === '/threads') {
      const body = await this.readJson(req);
      const title = String(body.title ?? 'New Thread');
      const repoPath = String(body.repoPath ?? process.cwd());
      const provider = (body.provider as ProviderId) ?? 'claude-code';
      const useWorktree = Boolean(body.useWorktree);

      const thread = await this.threadStore.createThread({
        title,
        repoPath,
        provider,
        model: body.model ? String(body.model) : undefined,
      });

      if (useWorktree) {
        const wt = await this.worktreeManager.createWorktree(
          repoPath,
          thread.threadId,
        );
        const updated = await this.threadStore.updateThread(thread.threadId, {
          worktreePath: wt.worktreePath,
          devPort: wt.devPort,
        });
        return this.sendJson(res, 201, { thread: updated });
      }

      return this.sendJson(res, 201, { thread });
    }

    const eventsMatch = url.pathname.match(/^\/threads\/([^/]+)\/events$/);
    if (req.method === 'GET' && eventsMatch) {
      const threadId = decodeURIComponent(eventsMatch[1]);
      const events = await this.threadStore.getEvents(threadId);
      return this.sendJson(res, 200, { events });
    }

    const turnMatch = url.pathname.match(/^\/threads\/([^/]+)\/turns$/);
    if (req.method === 'POST' && turnMatch) {
      const threadId = decodeURIComponent(turnMatch[1]);
      const body = await this.readJson(req);
      const prompt = String(body.prompt ?? '');
      const provider = body.provider as ProviderId | undefined;
      const model = body.model ? String(body.model) : undefined;
      const finalConfirm =
        body.finalConfirm !== undefined ? Boolean(body.finalConfirm) : true;
      if (this.onStartTurn) {
        void this.onStartTurn({
          threadId,
          prompt,
          provider,
          model,
          finalConfirm,
        }).catch(() => undefined);
      }
      return this.sendJson(res, 202, { ok: true, threadId });
    }

    const rollbackMatch = url.pathname.match(/^\/threads\/([^/]+)\/rollback$/);
    if (req.method === 'POST' && rollbackMatch) {
      const threadId = decodeURIComponent(rollbackMatch[1]);
      const body = await this.readJson(req);
      const checkpointId = String(body.checkpointId ?? '');
      const thread = await this.threadStore.getThread(threadId);
      if (!thread) {
        return this.sendJson(res, 404, { error: 'Thread not found' });
      }
      const targetDir = thread.worktreePath ?? thread.repoPath;
      const checkpoint = await this.worktreeManager.rollbackToCheckpoint(
        targetDir,
        threadId,
        checkpointId,
      );
      return this.sendJson(res, 200, { ok: true, checkpoint });
    }

    const approvalMatch = url.pathname.match(/^\/approvals\/([^/]+)$/);
    if (req.method === 'POST' && approvalMatch) {
      const approvalId = decodeURIComponent(approvalMatch[1]);
      const body = await this.readJson(req);
      const resolved = this.resolveApproval({
        approvalId,
        approved: Boolean(body.approved),
        decidedAt: Date.now(),
        reason: body.reason ? String(body.reason) : undefined,
      });
      return this.sendJson(res, resolved ? 200 : 404, { ok: resolved });
    }

    const pauseMatch = url.pathname.match(/^\/threads\/([^/]+)\/pause$/);
    if (req.method === 'POST' && pauseMatch && this.onPauseThread) {
      await this.onPauseThread(decodeURIComponent(pauseMatch[1]));
      return this.sendJson(res, 200, { ok: true });
    }

    const resumeMatch = url.pathname.match(/^\/threads\/([^/]+)\/resume$/);
    if (req.method === 'POST' && resumeMatch && this.onResumeThread) {
      await this.onResumeThread(decodeURIComponent(resumeMatch[1]));
      return this.sendJson(res, 200, { ok: true });
    }

    this.sendJson(res, 404, { error: 'Not found' });
  }
}
