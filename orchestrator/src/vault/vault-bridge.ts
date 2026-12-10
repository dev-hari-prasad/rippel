import { randomBytes } from 'node:crypto';
import type { RipplewrightPage } from '../ripplewright/ripplewright-page.js';
import type { VaultItemMetadata, VaultStore } from './vault-store.js';

export interface VaultFillResult {
  ok: boolean;
  filledFields: string[];
  warning?: string;
}

export interface VaultBridgeOptions {
  store: VaultStore;
  page: RipplewrightPage;
  isIncognito?: () => boolean;
  requestApproval?: (params: {
    item: VaultItemMetadata;
    origin: string;
  }) => Promise<boolean>;
}

/**
 * Blink Blind Protection Layer exposed to Ripplewright as `vault`.
 * Pulls secrets ephemerally from Chromium's native PasswordStore only after
 * exact origin + policy + Incognito checks pass, and never returns plaintext
 * characters to callers, LLM prompts, or logs.
 */
export class VaultBridge {
  private readonly store: VaultStore;
  private readonly page: RipplewrightPage;
  private readonly isIncognito: () => boolean;
  private readonly requestApproval?: VaultBridgeOptions['requestApproval'];

  constructor(options: VaultBridgeOptions) {
    this.store = options.store;
    this.page = options.page;
    this.isIncognito = options.isIncognito ?? (() => false);
    this.requestApproval = options.requestApproval;
  }

  private assertNotIncognito(): void {
    if (this.isIncognito()) {
      throw new Error('Blink Vault is hard-disabled in Incognito containers');
    }
  }

  async listForOrigin(origin: string): Promise<VaultItemMetadata[]> {
    this.assertNotIncognito();
    return this.store.listForOrigin(origin);
  }

  async fill(
    ref: string,
    itemId: string,
    field: 'password' | 'username' | 'totp' | 'cardNumber' | 'cvv' = 'password',
  ): Promise<VaultFillResult> {
    this.assertNotIncognito();
    const meta = await this.store.getMetadataById(itemId);
    if (!meta) {
      throw new Error(`Credential not found or Blink Vault is locked: ${itemId}`);
    }
    if (meta.policy === 'never') {
      throw new Error(
        `Blink Vault access denied by policy ("never") for ${meta.label}`,
      );
    }

    // Re-verify activeTab.origin === meta.allowedOrigin immediately before injection
    const activeUrl = await this.page.evaluate<string>('location.href');
    const activeOrigin = new URL(activeUrl).origin;
    if (activeOrigin !== meta.allowedOrigin) {
      throw new Error(
        `Origin mismatch: active tab is ${activeOrigin}, credential is restricted to ${meta.allowedOrigin}`,
      );
    }

    if (meta.policy === 'ask_every_time' || meta.type === 'card') {
      if (!this.requestApproval) {
        throw new Error(
          `Approval required for ${meta.label} (${meta.type}), but no approval handler is wired`,
        );
      }
      const approved = await this.requestApproval({
        item: meta,
        origin: activeOrigin,
      });
      if (!approved) {
        throw new Error(`User denied Blink Vault fill for ${meta.label}`);
      }
    }

    const secret = await this.store.fetchSecretForBlindFill(
      itemId,
      activeOrigin,
    );
    if (!secret) {
      throw new Error(`Unable to fetch credential secret for ${meta.label}`);
    }

    const secretMap: Record<typeof field, string | undefined> = {
      password: secret.password,
      username: secret.username,
      totp: secret.totpSecret,
      cardNumber: secret.cardNumber,
      cvv: secret.cvv,
    };
    const value = secretMap[field];
    if (!value) {
      throw new Error(
        `Credential ${meta.label} has no value for field "${field}"`,
      );
    }

    // Blind injection via RipplewrightPage (never returns the characters)
    await this.page.fillRef(ref, value);

    // Guard: warn if a password input was toggled to text right after fill
    let warning: string | undefined;
    if (field === 'password') {
      const entry = this.page.resolveRef(ref);
      if (entry.backendDOMNodeId !== undefined) {
        const currentType = await this.page
          .evaluate<string>(
            `document.activeElement?.getAttribute('type') ?? ''`,
          )
          .catch(() => '');
        if (String(currentType ?? '').toLowerCase() === 'text') {
          warning =
            'Password input type changed to "text" after vault.fill(); potential shoulder-surf or exfiltration risk.';
        }
      }
    }

    return { ok: true, filledFields: [field], warning };
  }

  async generateAndFillPassword(
    passwordRef: string,
    confirmRef?: string,
  ): Promise<{ ok: boolean; generated: true; length: number }> {
    this.assertNotIncognito();
    const generated = generateStrongPassword(20);
    await this.page.fillRef(passwordRef, generated);
    if (confirmRef) {
      await this.page.fillRef(confirmRef, generated);
    }
    return { ok: true, generated: true, length: generated.length };
  }
}

function generateStrongPassword(length = 20): string {
  const charset =
    'ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789!@#$%^&*_-';
  const bytes = randomBytes(length);
  let out = '';
  for (let i = 0; i < length; i += 1) {
    out += charset[bytes[i] % charset.length];
  }
  return out;
}
