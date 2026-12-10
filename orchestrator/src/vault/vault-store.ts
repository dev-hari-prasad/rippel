import { execFile } from 'node:child_process';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { promisify } from 'node:util';
import {
  InMemoryPasswordBackend,
  type ChromiumPasswordBackend,
  type NativeCredentialMetadata,
  type VaultItemSecret,
  type VaultItemType,
} from './password-store-backend.js';

const execFileAsync = promisify(execFile);

export type { VaultItemSecret, VaultItemType } from './password-store-backend.js';
export type VaultAccessPolicy = 'always_allow' | 'ask_every_time' | 'never';

export interface VaultItemMetadata extends NativeCredentialMetadata {
  policy: VaultAccessPolicy;
}

export interface BiometricAuthProvider {
  verifyBiometricPrompt(reason: string): Promise<boolean>;
}

export class LocalBiometricProvider implements BiometricAuthProvider {
  async verifyBiometricPrompt(reason: string): Promise<boolean> {
    if (
      process.platform === 'darwin' &&
      process.env.RIPPLE_REQUIRE_TOUCH_ID === '1'
    ) {
      try {
        await execFileAsync('swift', [
          '-e',
          `import LocalAuthentication; let ctx = LAContext(); var err: NSError?; guard ctx.canEvaluatePolicy(.deviceOwnerAuthentication, error: &err) else { exit(1) }; let sem = DispatchSemaphore(value: 0); var ok = false; ctx.evaluatePolicy(.deviceOwnerAuthentication, localizedReason: ${JSON.stringify(reason)}) { success, _ in ok = success; sem.signal() }; sem.wait(); exit(ok ? 0 : 1)`,
        ]);
        return true;
      } catch {
        return false;
      }
    }
    return true;
  }
}

/**
 * Blink Vault Policy & Protection Layer (`~/.ripple/blink-policies.json`).
 * Blink stores ZERO passwords, card numbers, or secrets itself — credentials
 * live exclusively in Chromium's native PasswordStore / Keychain (OSRipplept).
 */
export class VaultStore {
  private readonly policyPath: string;
  private readonly backend: ChromiumPasswordBackend;
  private readonly biometric: BiometricAuthProvider;
  private readonly sessionTtlMs: number;
  private policies = new Map<string, VaultAccessPolicy>();
  private unlockedUntil = 0;
  private policiesLoaded = false;

  constructor(options: {
    policyPath?: string;
    backend?: ChromiumPasswordBackend;
    biometric?: BiometricAuthProvider;
    sessionTtlMs?: number;
  } = {}) {
    this.policyPath =
      options.policyPath ??
      path.join(os.homedir(), '.ripple', 'blink-policies.json');
    this.backend = options.backend ?? new InMemoryPasswordBackend();
    this.biometric = options.biometric ?? new LocalBiometricProvider();
    this.sessionTtlMs = options.sessionTtlMs ?? 15 * 60 * 1000;
  }

  isUnlocked(): boolean {
    return Date.now() < this.unlockedUntil;
  }

  async unlock(reason = 'Unlock Blink Protection Layer'): Promise<boolean> {
    const ok = await this.biometric.verifyBiometricPrompt(reason);
    if (!ok) return false;
    await this.loadPolicies();
    this.unlockedUntil = Date.now() + this.sessionTtlMs;
    return true;
  }

  lock(): void {
    this.unlockedUntil = 0;
  }

  private async loadPolicies(): Promise<void> {
    if (this.policiesLoaded) return;
    this.policiesLoaded = true;
    try {
      const raw = await fs.readFile(this.policyPath, 'utf8');
      const parsed = JSON.parse(raw) as Record<string, VaultAccessPolicy>;
      for (const [id, policy] of Object.entries(parsed)) {
        this.policies.set(id, policy);
      }
    } catch (err) {
      if ((err as NodeJS.ErrnoException).code !== 'ENOENT') {
        throw err;
      }
    }
  }

  private async savePolicies(): Promise<void> {
    await fs.mkdir(path.dirname(this.policyPath), { recursive: true });
    const obj = Object.fromEntries(this.policies.entries());
    await fs.writeFile(this.policyPath, JSON.stringify(obj, null, 2), {
      mode: 0o600,
    });
  }

  private policyFor(meta: NativeCredentialMetadata): VaultAccessPolicy {
    return (
      this.policies.get(meta.id) ??
      (meta.type === 'card' ? 'ask_every_time' : 'always_allow')
    );
  }

  async addItem(params: {
    type: VaultItemType;
    label: string;
    allowedOrigin: string;
    policy?: VaultAccessPolicy;
    usernameHint?: string;
    secret: VaultItemSecret;
  }): Promise<VaultItemMetadata> {
    if (!this.isUnlocked()) {
      await this.unlock('Save credential via Chromium Password Store');
    }
    const meta = await this.backend.saveCredential({
      type: params.type,
      label: params.label,
      allowedOrigin: params.allowedOrigin,
      usernameHint: params.usernameHint,
      secret: params.secret,
    });
    const policy =
      params.policy ??
      (params.type === 'card' ? 'ask_every_time' : 'always_allow');
    this.policies.set(meta.id, policy);
    await this.savePolicies();
    return { ...meta, policy };
  }

  async listForOrigin(origin: string): Promise<VaultItemMetadata[]> {
    if (!this.isUnlocked()) return [];
    await this.loadPolicies();
    const list = await this.backend.listForOrigin(origin);
    return list
      .map((meta) => ({ ...meta, policy: this.policyFor(meta) }))
      .filter((item) => item.policy !== 'never');
  }

  async listAllMetadata(): Promise<VaultItemMetadata[]> {
    if (!this.isUnlocked()) return [];
    await this.loadPolicies();
    const list = await this.backend.listMetadata();
    return list.map((meta) => ({ ...meta, policy: this.policyFor(meta) }));
  }

  async updatePolicy(
    itemId: string,
    policy: VaultAccessPolicy,
  ): Promise<VaultItemMetadata> {
    if (!this.isUnlocked()) {
      throw new Error('Blink Vault is locked');
    }
    await this.loadPolicies();
    const all = await this.backend.listMetadata();
    const meta = all.find((m) => m.id === itemId);
    if (!meta) {
      throw new Error(`Credential not found in Chromium Password Store: ${itemId}`);
    }
    this.policies.set(itemId, policy);
    await this.savePolicies();
    return { ...meta, policy };
  }

  async deleteItem(itemId: string): Promise<boolean> {
    if (!this.isUnlocked()) {
      throw new Error('Blink Vault is locked');
    }
    const deleted = await this.backend.removeCredential(itemId);
    if (deleted) {
      this.policies.delete(itemId);
      await this.savePolicies();
    }
    return deleted;
  }

  async getMetadataById(
    itemId: string,
  ): Promise<VaultItemMetadata | undefined> {
    if (!this.isUnlocked()) return undefined;
    await this.loadPolicies();
    const all = await this.backend.listMetadata();
    const meta = all.find((m) => m.id === itemId);
    return meta ? { ...meta, policy: this.policyFor(meta) } : undefined;
  }

  async fetchSecretForBlindFill(
    itemId: string,
    expectedOrigin: string,
  ): Promise<VaultItemSecret | undefined> {
    if (!this.isUnlocked()) return undefined;
    return this.backend.getSecretForBlindFill(itemId, expectedOrigin);
  }
}
