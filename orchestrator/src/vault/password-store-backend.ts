import { execFile } from 'node:child_process';
import { randomUUID } from 'node:crypto';
import { promisify } from 'node:util';

const execFileAsync = promisify(execFile);

export type VaultItemType = 'login' | 'card' | 'identity' | 'env_secret';

export interface VaultItemSecret {
  username?: string;
  password?: string;
  totpSecret?: string;
  cardholder?: string;
  cardNumber?: string;
  expiry?: string;
  cvv?: string;
  name?: string;
  email?: string;
  phone?: string;
  address?: string;
  envKey?: string;
  envValue?: string;
}

export interface NativeCredentialMetadata {
  id: string;
  type: VaultItemType;
  label: string;
  allowedOrigin: string;
  usernameHint?: string;
  source: 'chromium_password_store' | 'chromium_autofill' | 'dev_memory';
}

export interface ChromiumPasswordBackend {
  listMetadata(): Promise<NativeCredentialMetadata[]>;
  listForOrigin(origin: string): Promise<NativeCredentialMetadata[]>;
  getSecretForBlindFill(
    id: string,
    expectedOrigin: string,
  ): Promise<VaultItemSecret | undefined>;
  saveCredential(params: {
    type: VaultItemType;
    label: string;
    allowedOrigin: string;
    usernameHint?: string;
    secret: VaultItemSecret;
  }): Promise<NativeCredentialMetadata>;
  removeCredential(id: string): Promise<boolean>;
}

/**
 * Reads credential metadata directly from Chromium/Ripple's native `Login Data`
 * SQLite database (immutable RO URI so the browser DB is never locked) and
 * delegates encrypted secret retrieval/writes to Chromium's PasswordStore /
 * OSRipplept bridge. Blink itself stores zero passwords.
 */
export class ChromiumLoginDataBackend implements ChromiumPasswordBackend {
  constructor(
    private readonly loginDataPath: string,
    private readonly bridgeFetchSecret?: (
      id: string,
      origin: string,
    ) => Promise<VaultItemSecret | undefined>,
  ) {}

  async listMetadata(): Promise<NativeCredentialMetadata[]> {
    const uri = `file:${this.loginDataPath}?mode=ro&immutable=1`;
    const sql = `
      SELECT id, origin_url AS originUrl, signon_realm AS signonRealm, username_value AS username
      FROM logins
      WHERE blacklisted_by_user = 0
      ORDER BY date_last_used DESC, date_created DESC
      LIMIT 200;
    `;
    try {
      const { stdout } = await execFileAsync(
        'sqlite3',
        ['-json', uri, sql],
        { timeout: 5_000 },
      );
      const rows = JSON.parse(stdout.trim() || '[]') as Array<{
        id: number;
        originUrl: string;
        signonRealm: string;
        username: string;
      }>;
      return rows.map((r) => {
        const origin = safeOrigin(r.originUrl || r.signonRealm);
        return {
          id: `chr_${r.id}`,
          type: 'login' as const,
          label: safeHostLabel(origin),
          allowedOrigin: origin,
          usernameHint: r.username || undefined,
          source: 'chromium_password_store' as const,
        };
      });
    } catch {
      return [];
    }
  }

  async listForOrigin(origin: string): Promise<NativeCredentialMetadata[]> {
    const normalized = new URL(origin).origin;
    const all = await this.listMetadata();
    return all.filter((item) => item.allowedOrigin === normalized);
  }

  async getSecretForBlindFill(
    id: string,
    expectedOrigin: string,
  ): Promise<VaultItemSecret | undefined> {
    if (!this.bridgeFetchSecret) {
      throw new Error(
        'Chromium RippleLocalBridge secret provider is not connected; cannot decrypt OSRipplept password outside browser process.',
      );
    }
    return this.bridgeFetchSecret(id, expectedOrigin);
  }

  async saveCredential(): Promise<NativeCredentialMetadata> {
    throw new Error(
      'Saving new credentials requires an active Chromium PasswordStore / RippleLocalBridge session.',
    );
  }

  async removeCredential(): Promise<boolean> {
    throw new Error(
      'Deleting credentials requires an active Chromium PasswordStore / RippleLocalBridge session.',
    );
  }
}

/**
 * Ephemeral in-memory backend used for local dev previews and unit tests
 * without storing any credentials on disk.
 */
export class InMemoryPasswordBackend implements ChromiumPasswordBackend {
  private readonly entries = new Map<
    string,
    NativeCredentialMetadata & { secret: VaultItemSecret }
  >();

  async listMetadata(): Promise<NativeCredentialMetadata[]> {
    return Array.from(this.entries.values()).map(({ secret: _s, ...meta }) => meta);
  }

  async listForOrigin(origin: string): Promise<NativeCredentialMetadata[]> {
    const normalized = new URL(origin).origin;
    const out: NativeCredentialMetadata[] = [];
    for (const entry of this.entries.values()) {
      if (entry.allowedOrigin === normalized) {
        const { secret: _s, ...meta } = entry;
        out.push(meta);
      }
    }
    return out;
  }

  async getSecretForBlindFill(
    id: string,
    expectedOrigin: string,
  ): Promise<VaultItemSecret | undefined> {
    const entry = this.entries.get(id);
    if (!entry) return undefined;
    if (entry.allowedOrigin !== new URL(expectedOrigin).origin) {
      return undefined;
    }
    return entry.secret;
  }

  async saveCredential(params: {
    type: VaultItemType;
    label: string;
    allowedOrigin: string;
    usernameHint?: string;
    secret: VaultItemSecret;
  }): Promise<NativeCredentialMetadata> {
    const id = `chr_${randomUUID().slice(0, 8)}`;
    const normalizedOrigin = new URL(params.allowedOrigin).origin;
    const meta: NativeCredentialMetadata = {
      id,
      type: params.type,
      label: params.label,
      allowedOrigin: normalizedOrigin,
      usernameHint: params.usernameHint ?? params.secret.username,
      source: 'dev_memory',
    };
    this.entries.set(id, { ...meta, secret: params.secret });
    return meta;
  }

  async removeCredential(id: string): Promise<boolean> {
    return this.entries.delete(id);
  }
}

function safeOrigin(raw: string): string {
  try {
    return new URL(raw).origin;
  } catch {
    return raw;
  }
}

function safeHostLabel(origin: string): string {
  try {
    return new URL(origin).hostname;
  } catch {
    return origin;
  }
}
