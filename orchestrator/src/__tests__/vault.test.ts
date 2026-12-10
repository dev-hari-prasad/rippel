import { EventEmitter } from 'node:events';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { describe, expect, it } from 'vitest';
import type { CdpTransport } from '../ripplewright/cdp-client.js';
import { RipplewrightPage } from '../ripplewright/ripplewright-page.js';
import { InMemoryPasswordBackend } from '../vault/password-store-backend.js';
import { VaultBridge } from '../vault/vault-bridge.js';
import { VaultStore } from '../vault/vault-store.js';

class VaultMockCdp extends EventEmitter implements CdpTransport {
  insertedTexts: string[] = [];
  activeUrl = 'https://staging.example.com/login';

  async send<T = Record<string, unknown>>(
    method: string,
    params?: Record<string, unknown>,
  ): Promise<T> {
    if (method === 'Accessibility.getFullAXTree') {
      return {
        nodes: [
          {
            nodeId: '1',
            role: { type: 'role', value: 'RootWebArea' },
            childIds: ['2'],
          },
          {
            nodeId: '2',
            role: { type: 'role', value: 'textbox' },
            name: { type: 'computedString', value: 'Password' },
            backendDOMNodeId: 42,
          },
        ],
      } as T;
    }
    if (method === 'DOMSnapshot.captureSnapshot') {
      return {
        strings: ['INPUT', 'type', 'password'],
        documents: [
          {
            nodes: {
              backendNodeId: [42],
              nodeName: [0],
              attributes: [[1, 2]],
              isClickable: { index: [] },
            },
            layout: { nodeIndex: [0], bounds: [[0, 0, 100, 30]] },
          },
        ],
      } as T;
    }
    if (method === 'Runtime.evaluate') {
      const expr = String(params?.expression ?? '');
      if (expr === 'location.href') {
        return { result: { value: this.activeUrl } } as T;
      }
      return {
        result: {
          value: { url: this.activeUrl, title: 'Login', webMcpTools: [] },
        },
      } as T;
    }
    if (method === 'Input.insertText') {
      this.insertedTexts.push(String(params?.text ?? ''));
    }
    return {} as T;
  }

  async close(): Promise<void> {}
}

describe('Blink Vault Protection Layer over Chromium PasswordStore', () => {
  it('stores only policies on disk (zero passwords), returns metadata only, and fills blindly', async () => {
    const tmpDir = await fs.mkdtemp(path.join(os.tmpdir(), 'ripple-blink-'));
    const policyPath = path.join(tmpDir, 'blink-policies.json');
    const backend = new InMemoryPasswordBackend();
    const store = new VaultStore({ policyPath, backend });

    const meta = await store.addItem({
      type: 'login',
      label: 'Staging Admin',
      allowedOrigin: 'https://staging.example.com/login',
      secret: { username: 'alice', password: 'TopSecretPassword!99' },
    });

    // Blink policy file must NEVER contain passwords or usernames
    const rawPolicies = await fs.readFile(policyPath, 'utf8');
    expect(rawPolicies).toContain('always_allow');
    expect(rawPolicies).not.toContain('TopSecretPassword!99');
    expect(rawPolicies).not.toContain('alice');

    const cdp = new VaultMockCdp();
    const page = new RipplewrightPage({
      cdp,
      artifactDir: tmpDir,
      downloadDir: tmpDir,
    });
    await page.snapshot();

    const vault = new VaultBridge({ store, page });
    const list = await vault.listForOrigin('https://staging.example.com');
    expect(list).toHaveLength(1);
    expect(JSON.stringify(list)).not.toContain('TopSecretPassword!99');

    const fillRes = await vault.fill('f0:e1', meta.id, 'password');
    expect(fillRes).toEqual({
      ok: true,
      filledFields: ['password'],
      warning: undefined,
    });
    expect(cdp.insertedTexts).toEqual(['TopSecretPassword!99']);

    // Origin mismatch must block mid-flight redirect theft
    cdp.activeUrl = 'https://evil.example.com/phish';
    await expect(vault.fill('f0:e1', meta.id, 'password')).rejects.toThrow(
      /Origin mismatch/,
    );
  });

  it('hard-disables Blink Vault in Incognito containers', async () => {
    const tmpDir = await fs.mkdtemp(path.join(os.tmpdir(), 'ripple-blink-inc-'));
    const store = new VaultStore({
      policyPath: path.join(tmpDir, 'blink-policies.json'),
      backend: new InMemoryPasswordBackend(),
    });
    const cdp = new VaultMockCdp();
    const page = new RipplewrightPage({
      cdp,
      artifactDir: tmpDir,
      downloadDir: tmpDir,
    });
    const vault = new VaultBridge({ store, page, isIncognito: () => true });

    await expect(
      vault.listForOrigin('https://staging.example.com'),
    ).rejects.toThrow(/Incognito/);
  });
});
