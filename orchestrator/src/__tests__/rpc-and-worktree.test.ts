import { execFile } from 'node:child_process';
import { EventEmitter } from 'node:events';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { promisify } from 'node:util';
import { afterEach, describe, expect, it } from 'vitest';
import { RpcServer } from '../core/rpc-server.js';
import { ThreadStore } from '../core/thread-store.js';
import { WorktreeManager } from '../core/worktree-manager.js';
import type { CdpTransport } from '../ripplewright/cdp-client.js';
import { RipplewrightPage } from '../ripplewright/ripplewright-page.js';
import { ProviderRegistry } from '../providers/provider-adapter.js';
import { SkillsRunner } from '../skills/skills-runner.js';
import { InMemoryPasswordBackend } from '../vault/password-store-backend.js';
import { VaultStore } from '../vault/vault-store.js';

const execFileAsync = promisify(execFile);

class OopifMockCdp extends EventEmitter implements CdpTransport {
  calls: Array<{ method: string; sessionId?: string }> = [];

  getChildSessions() {
    return [
      {
        sessionId: 'child-iframe-1',
        type: 'iframe',
        url: 'https://payments.example.com/frame',
      },
    ];
  }

  async send<T = Record<string, unknown>>(
    method: string,
    _params?: Record<string, unknown>,
    sessionId?: string,
  ): Promise<T> {
    this.calls.push({ method, sessionId });
    if (method === 'Accessibility.getFullAXTree') {
      if (sessionId === 'child-iframe-1') {
        return {
          nodes: [
            {
              nodeId: 'c1',
              role: { type: 'role', value: 'RootWebArea' },
              childIds: ['c2'],
            },
            {
              nodeId: 'c2',
              role: { type: 'role', value: 'button' },
              name: { type: 'computedString', value: 'Pay in Iframe' },
              backendDOMNodeId: 501,
            },
          ],
        } as T;
      }
      return {
        nodes: [
          {
            nodeId: 'm1',
            role: { type: 'role', value: 'RootWebArea' },
            childIds: ['m2'],
          },
          {
            nodeId: 'm2',
            role: { type: 'role', value: 'textbox' },
            name: { type: 'computedString', value: '2FA Code' },
            backendDOMNodeId: 101,
          },
        ],
      } as T;
    }
    if (method === 'DOMSnapshot.captureSnapshot') {
      if (sessionId === 'child-iframe-1') {
        return {
          strings: ['BUTTON'],
          documents: [
            {
              nodes: {
                backendNodeId: [501],
                nodeName: [0],
                attributes: [[]],
                isClickable: { index: [0] },
              },
              layout: { nodeIndex: [0], bounds: [[20, 20, 90, 30]] },
            },
          ],
        } as T;
      }
      return {
        strings: ['INPUT', 'autocomplete', 'one-time-code'],
        documents: [
          {
            nodes: {
              backendNodeId: [101],
              nodeName: [0],
              attributes: [[1, 2]],
              isClickable: { index: [] },
            },
            layout: { nodeIndex: [0], bounds: [[10, 10, 120, 30]] },
          },
        ],
      } as T;
    }
    if (method === 'Runtime.evaluate') {
      return {
        result: {
          value: {
            url: 'https://app.example.com/checkout',
            title: 'Checkout',
            webMcpTools: [],
          },
        },
      } as T;
    }
    return {} as T;
  }

  async close(): Promise<void> {}
}

describe('RpcServer, WorktreeManager & OOPIF Ripplewright', () => {
  const servers: RpcServer[] = [];

  afterEach(async () => {
    while (servers.length > 0) {
      await servers.pop()!.stop();
    }
  });

  it('enforces auth and exposes metadata-only Vault, Providers, and Skills RPCs', async () => {
    const tmpDir = await fs.mkdtemp(path.join(os.tmpdir(), 'ripple-rpc-'));
    const threadStore = new ThreadStore({ baseDir: tmpDir });
    const worktreeManager = new WorktreeManager();
    const vaultStore = new VaultStore({
      policyPath: path.join(tmpDir, 'blink-policies.json'),
      backend: new InMemoryPasswordBackend(),
    });
    const rpc = new RpcServer({
      port: 0,
      threadStore,
      worktreeManager,
      vaultStore,
      providers: new ProviderRegistry(),
      skillsRunner: new SkillsRunner(path.join(tmpDir, 'skills')),
    });
    servers.push(rpc);

    const { port, token } = await rpc.start();
    const base = `http://127.0.0.1:${port}`;
    const headers = {
      'Content-Type': 'application/json',
      Authorization: `Bearer ${token}`,
    };

    // Reject unauthenticated calls
    const unauth = await fetch(`${base}/health`);
    expect(unauth.status).toBe(401);

    // Unlock and add vault item
    const unlockRes = await fetch(`${base}/vault/unlock`, {
      method: 'POST',
      headers,
    });
    expect(unlockRes.status).toBe(200);

    const addRes = await fetch(`${base}/vault/items`, {
      method: 'POST',
      headers,
      body: JSON.stringify({
        type: 'login',
        label: 'GitHub',
        allowedOrigin: 'https://github.com',
        secret: { username: 'santa24', password: 'UltraSecretValue!1' },
      }),
    });
    expect(addRes.status).toBe(201);

    // List returns metadata only — zero secret characters
    const listRes = await fetch(`${base}/vault/items`, { headers });
    const listBody = await listRes.text();
    expect(listRes.status).toBe(200);
    expect(listBody).toContain('GitHub');
    expect(listBody).not.toContain('UltraSecretValue!1');

    // Update policy & check providers/skills
    const parsed = JSON.parse(listBody) as { items: Array<{ id: string }> };
    const patchRes = await fetch(
      `${base}/vault/items/${parsed.items[0].id}/policy`,
      {
        method: 'PATCH',
        headers,
        body: JSON.stringify({ policy: 'ask_every_time' }),
      },
    );
    expect(patchRes.status).toBe(200);

    const skillsRes = await fetch(`${base}/skills`, { headers });
    const skillsData = (await skillsRes.json()) as {
      skills: Array<{ name: string }>;
    };
    expect(skillsData.skills.map((s) => s.name)).toContain('qa-staging');

    const providersRes = await fetch(`${base}/providers/auth`, { headers });
    expect(providersRes.status).toBe(200);
  });

  it('creates shadow-git checkpoints and rolls back file edits cleanly', async () => {
    const repoDir = await fs.mkdtemp(path.join(os.tmpdir(), 'ripple-git-'));
    await execFileAsync('git', ['init'], { cwd: repoDir });
    await execFileAsync('git', ['config', 'user.email', 'test@ripple.local'], {
      cwd: repoDir,
    });
    await execFileAsync('git', ['config', 'user.name', 'Ripple Test'], {
      cwd: repoDir,
    });

    const targetFile = path.join(repoDir, 'app.txt');
    await fs.writeFile(targetFile, 'v1-clean\n', 'utf8');
    await execFileAsync('git', ['add', '.'], { cwd: repoDir });
    await execFileAsync('git', ['commit', '-m', 'init'], { cwd: repoDir });

    const manager = new WorktreeManager({ minPort: 4150, maxPort: 4160 });
    const port = await manager.allocatePort('thr_1');
    expect(port).toBeGreaterThanOrEqual(4150);
    expect(port).toBeLessThanOrEqual(4160);

    const chk = await manager.createCheckpoint(repoDir, 'thr_1', 'before-edit');
    await fs.writeFile(targetFile, 'v2-broken\n', 'utf8');
    await fs.writeFile(path.join(repoDir, 'extra.tmp'), 'junk', 'utf8');

    await manager.rollbackToCheckpoint(repoDir, 'thr_1', chk.checkpointId);
    const restored = await fs.readFile(targetFile, 'utf8');
    expect(restored).toBe('v1-clean\n');
    await expect(
      fs.access(path.join(repoDir, 'extra.tmp')),
    ).rejects.toThrow();
  });

  it('routes OOPIF iframe refs to child sessionId and detects MFA inputs', async () => {
    const tmpDir = await fs.mkdtemp(path.join(os.tmpdir(), 'ripple-oopif-'));
    const cdp = new OopifMockCdp();
    const page = new RipplewrightPage({
      cdp,
      artifactDir: tmpDir,
      downloadDir: tmpDir,
    });

    const snap = await page.snapshot();
    expect(snap.text).toContain('iframe[f1]:');
    expect(snap.text).toContain('[f1:e1] button "Pay in Iframe"');
    expect(page.consumeSignalsFooter()).toContain('mfa_detected');

    await page.clickRef('f1:e1');
    const clickCall = cdp.calls.find(
      (c) =>
        c.method === 'Input.dispatchMouseEvent' &&
        c.sessionId === 'child-iframe-1',
    );
    expect(clickCall).toBeDefined();
  });
});
