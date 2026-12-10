import {
  Copy01Icon,
  CreditCardIcon,
  Delete02Icon,
  FingerPrintIcon,
  Globe02Icon,
  Key01Icon,
  LockIcon,
  PlusSignIcon,
  Search01Icon,
  Shield01Icon,
  ShieldKeyIcon,
  SparklesIcon,
  Tick02Icon,
  UserIcon,
  ViewIcon,
  ViewOffIcon,
  CommandLineIcon,
} from '@hugeicons/core-free-icons';
import { Vault as PhosphorVault } from '@phosphor-icons/react';
import { useEffect, useMemo, useState } from 'preact/hooks';
import { Badge } from './components/ui/Badge';
import { OriginBrandIcon } from './components/ui/BrandIcon';
import { Button } from './components/ui/Button';
import { Input, Select } from './components/ui/Controls';
import { AppIcon } from './components/ui/Icon';
import { cn } from './lib/utils';
import type {
  VaultAccessPolicy,
  VaultItemMetadata,
  VaultItemType,
} from './types';

interface VaultPanelProps {
  rpcUrl: string;
  token: string;
}

const CATEGORIES: Array<{ id: 'all' | VaultItemType; label: string }> = [
  { id: 'all', label: 'All Items' },
  { id: 'login', label: 'Logins' },
  { id: 'card', label: 'Cards' },
  { id: 'identity', label: 'Identities' },
  { id: 'env_secret', label: 'Env Secrets' },
];

const POLICY_META: Record<
  VaultAccessPolicy,
  { label: string; dotClass: string }
> = {
  always_allow: { label: 'Always Allow', dotClass: 'bg-emerald-500' },
  ask_every_time: { label: 'Ask Every Time', dotClass: 'bg-amber-500' },
  never: { label: 'Never', dotClass: 'bg-red-500' },
};

function generateStrongPassword(length = 20): string {
  const charset =
    'ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789!@#$%^&*_-';
  const bytes = new Uint8Array(length);
  crypto.getRandomValues(bytes);
  return Array.from(bytes, (b) => charset[b % charset.length]).join('');
}

function itemTypeIcon(type: VaultItemType) {
  switch (type) {
    case 'card':
      return CreditCardIcon;
    case 'identity':
      return UserIcon;
    case 'env_secret':
      return CommandLineIcon;
    default:
      return Key01Icon;
  }
}

export default function VaultPanel({ rpcUrl, token }: VaultPanelProps) {
  const [unlocked, setUnlocked] = useState(false);
  const [items, setItems] = useState<VaultItemMetadata[]>([]);
  const [search, setSearch] = useState('');
  const [category, setCategory] = useState<'all' | VaultItemType>('all');
  const [showAdd, setShowAdd] = useState(false);
  const [copiedId, setCopiedId] = useState<string | null>(null);
  const [showSecretInput, setShowSecretInput] = useState(false);

  const [newType, setNewType] = useState<VaultItemType>('login');
  const [newLabel, setNewLabel] = useState('');
  const [newOrigin, setNewOrigin] = useState('https://');
  const [newUsername, setNewUsername] = useState('');
  const [newSecret, setNewSecret] = useState('');
  const [newPolicy, setNewPolicy] = useState<VaultAccessPolicy>('always_allow');

  const headers = useMemo(
    () => ({
      'Content-Type': 'application/json',
      Authorization: `Bearer ${token}`,
    }),
    [token],
  );

  async function refresh() {
    if (!token) return;
    const statusRes = await fetch(`${rpcUrl}/vault/status`, { headers });
    if (!statusRes.ok) return;
    const status = (await statusRes.json()) as { unlocked: boolean };
    setUnlocked(status.unlocked);
    if (status.unlocked) {
      const listRes = await fetch(`${rpcUrl}/vault/items`, { headers });
      if (listRes.ok) {
        const data = (await listRes.json()) as { items: VaultItemMetadata[] };
        setItems(data.items ?? []);
      }
    } else {
      setItems([]);
    }
  }

  useEffect(() => {
    void refresh();
  }, [token, rpcUrl]);

  async function handleUnlock() {
    const res = await fetch(`${rpcUrl}/vault/unlock`, {
      method: 'POST',
      headers,
    });
    if (res.ok) {
      await refresh();
    }
  }

  async function handleLock() {
    await fetch(`${rpcUrl}/vault/lock`, { method: 'POST', headers });
    setUnlocked(false);
    setItems([]);
  }

  async function handleAddItem() {
    if (!newLabel.trim() || !newOrigin.trim()) return;
    const secretPayload =
      newType === 'card'
        ? { cardholder: newUsername, cardNumber: newSecret }
        : newType === 'env_secret'
          ? { envKey: newUsername, envValue: newSecret }
          : { username: newUsername, password: newSecret };

    const res = await fetch(`${rpcUrl}/vault/items`, {
      method: 'POST',
      headers,
      body: JSON.stringify({
        type: newType,
        label: newLabel,
        allowedOrigin: newOrigin,
        usernameHint: newUsername,
        policy: newPolicy,
        secret: secretPayload,
      }),
    });
    if (res.ok) {
      setShowAdd(false);
      setNewLabel('');
      setNewUsername('');
      setNewSecret('');
      await refresh();
    }
  }

  async function handlePolicyChange(
    itemId: string,
    policy: VaultAccessPolicy,
  ) {
    await fetch(`${rpcUrl}/vault/items/${itemId}/policy`, {
      method: 'PATCH',
      headers,
      body: JSON.stringify({ policy }),
    });
    await refresh();
  }

  async function handleDelete(itemId: string) {
    await fetch(`${rpcUrl}/vault/items/${itemId}`, {
      method: 'DELETE',
      headers,
    });
    await refresh();
  }

  function handleCopyHint(item: VaultItemMetadata) {
    if (!item.usernameHint) return;
    void navigator.clipboard?.writeText(item.usernameHint);
    setCopiedId(item.id);
    setTimeout(
      () => setCopiedId((prev) => (prev === item.id ? null : prev)),
      1500,
    );
  }

  const filtered = useMemo(() => {
    const q = search.trim().toLowerCase();
    return items.filter((item) => {
      if (category !== 'all' && item.type !== category) return false;
      if (!q) return true;
      return (
        item.label.toLowerCase().includes(q) ||
        item.allowedOrigin.toLowerCase().includes(q) ||
        (item.usernameHint ?? '').toLowerCase().includes(q)
      );
    });
  }, [items, category, search]);

  const countsByCategory = useMemo(() => {
    const counts: Record<string, number> = { all: items.length };
    for (const item of items) {
      counts[item.type] = (counts[item.type] ?? 0) + 1;
    }
    return counts;
  }, [items]);

  if (!unlocked) {
    return (
      <div className="flex h-full items-center justify-center bg-[#fafafa] dark:bg-[#16181c] p-6">
        <div className="ripple-card w-full max-w-sm rounded-2xl p-7 text-center">
          <div className="mx-auto mb-4 flex h-11 w-11 items-center justify-center rounded-xl bg-zinc-50 text-zinc-900 dark:bg-white/[0.06] dark:text-zinc-100">
            <AppIcon icon={ShieldKeyIcon} fallback={PhosphorVault} size={22} />
          </div>
          <h3 className="text-[15px] font-semibold tracking-tight text-zinc-900 dark:text-zinc-100">
            Blink Vault
          </h3>
          <p className="mt-1 text-xs text-zinc-500 dark:text-zinc-400">
            Chromium PasswordStore · Touch ID protected
          </p>
          <Button
            variant="primary"
            size="lg"
            className="mt-5 w-full rounded-xl"
            onClick={handleUnlock}
          >
            <AppIcon icon={FingerPrintIcon} size={16} />
            <span>Unlock with Touch ID / Keychain</span>
          </Button>
        </div>
      </div>
    );
  }

  return (
    <div className="h-full overflow-y-auto bg-[#fafafa] dark:bg-[#16181c]">
      <div className="mx-auto flex max-w-2xl flex-col gap-4 px-6 py-6">
        {/* Header */}
        <div className="flex items-center justify-between">
          <div className="flex items-center gap-2.5">
            <div className="flex h-8 w-8 items-center justify-center rounded-lg bg-zinc-100 text-zinc-800 dark:bg-white/[0.06] dark:text-zinc-200">
              <AppIcon fallback={PhosphorVault} size={16} />
            </div>
            <div>
              <h2 className="text-sm font-semibold tracking-tight text-zinc-900 dark:text-zinc-100">
                Blink Vault
              </h2>
            </div>
          </div>

          <div className="flex items-center gap-1.5">
            <Button
              variant={showAdd ? 'secondary' : 'primary'}
              size="sm"
              className="rounded-lg"
              onClick={() => setShowAdd((v) => !v)}
            >
              <AppIcon icon={PlusSignIcon} size={13} />
              <span>{showAdd ? 'Cancel' : 'New Item'}</span>
            </Button>
            <Button variant="default" size="sm" onClick={handleLock}>
              <AppIcon icon={LockIcon} size={13} />
              <span>Lock</span>
            </Button>
          </div>
        </div>

        {/* Search */}
        <div className="relative">
          <span className="pointer-events-none absolute left-3 top-1/2 -translate-y-1/2 text-zinc-400">
            <AppIcon icon={Search01Icon} size={14} />
          </span>
          <Input
            type="search"
            className="h-9 rounded-xl pl-9"
            placeholder="Search logins, cards, origins..."
            value={search}
            onChange={(e) => setSearch(e.currentTarget.value)}
          />
        </div>

        {/* Category Pills */}
        <div className="flex flex-wrap items-center gap-1.5">
          {CATEGORIES.map((c) => {
            const active = category === c.id;
            const count = countsByCategory[c.id] ?? 0;
            return (
              <button
                key={c.id}
                type="button"
                onClick={() => setCategory(c.id)}
                className={cn(
                  'bencho-tactile inline-flex items-center gap-1.5 rounded-full border px-3 py-1 text-xs font-medium cursor-pointer',
                  active
                    ? 'border-zinc-900 bg-zinc-900 text-white dark:border-zinc-100 dark:bg-zinc-100 dark:text-zinc-900'
                    : 'border-black/[0.08] bg-white text-zinc-600 hover:border-black/[0.15] hover:text-zinc-900 dark:border-white/[0.08] dark:bg-[#1c1f25] dark:text-zinc-400 dark:hover:border-white/[0.16] dark:hover:text-zinc-100',
                )}
              >
                <span>{c.label}</span>
                <span
                  className={cn(
                    'rounded-full px-1.5 text-[10px]',
                    active
                      ? 'bg-white/20 text-white dark:bg-black/15 dark:text-zinc-900'
                      : 'bg-zinc-100 text-zinc-500 dark:bg-white/[0.07] dark:text-zinc-400',
                  )}
                >
                  {count}
                </span>
              </button>
            );
          })}
        </div>

        {/* Add Drawer */}
        {showAdd && (
          <div className="ripple-card rounded-2xl p-4 space-y-3">
            <div className="flex items-center justify-between">
              <span className="text-xs font-semibold text-zinc-900 dark:text-zinc-100">
                Save to Chromium Password Store
              </span>
              <Badge variant="accent">
                <AppIcon icon={Shield01Icon} size={11} />
                OSRipplept / Keychain
              </Badge>
            </div>

            <div className="grid grid-cols-2 gap-2.5">
              <Select
                className="h-8"
                value={newType}
                onChange={(e) =>
                  setNewType(e.currentTarget.value as VaultItemType)
                }
              >
                <option value="login">Login</option>
                <option value="card">Card</option>
                <option value="identity">Identity</option>
                <option value="env_secret">Env Secret</option>
              </Select>
              <Input
                placeholder="Label (e.g. GitHub)"
                value={newLabel}
                onChange={(e) => setNewLabel(e.currentTarget.value)}
              />
              <Input
                placeholder="Origin (https://github.com)"
                value={newOrigin}
                onChange={(e) => setNewOrigin(e.currentTarget.value)}
              />
              <Input
                placeholder={
                  newType === 'env_secret' ? 'Env Key' : 'Username / Hint'
                }
                value={newUsername}
                onChange={(e) => setNewUsername(e.currentTarget.value)}
              />
            </div>

            <div className="flex items-center gap-2">
              <div className="relative flex-1">
                <Input
                  type={showSecretInput ? 'text' : 'password'}
                  className="pr-8 font-mono"
                  placeholder="Secret value (never returned to UI)"
                  value={newSecret}
                  onChange={(e) => setNewSecret(e.currentTarget.value)}
                />
                <button
                  type="button"
                  onClick={() => setShowSecretInput((v) => !v)}
                  className="absolute right-2.5 top-1/2 -translate-y-1/2 text-zinc-400 hover:text-zinc-700 dark:text-zinc-500 dark:hover:text-zinc-200 cursor-pointer"
                >
                  <AppIcon
                    icon={showSecretInput ? ViewOffIcon : ViewIcon}
                    size={14}
                  />
                </button>
              </div>
              <Button
                variant="default"
                size="md"
                onClick={() => setNewSecret(generateStrongPassword(20))}
              >
                <AppIcon icon={SparklesIcon} size={13} />
                <span>Generate</span>
              </Button>
            </div>

            <div className="flex items-center justify-between gap-2 pt-1">
              <Select
                className="h-8 flex-1"
                value={newPolicy}
                onChange={(e) =>
                  setNewPolicy(e.currentTarget.value as VaultAccessPolicy)
                }
              >
                <option value="always_allow">Always Allow (Dev/Staging)</option>
                <option value="ask_every_time">Ask Every Time</option>
                <option value="never">Never (Agent Excluded)</option>
              </Select>
              <Button variant="primary" size="md" onClick={handleAddItem}>
                Save Item
              </Button>
            </div>
          </div>
        )}

        {/* Item List */}
        <div className="flex flex-col gap-2">
          {filtered.length === 0 ? (
            <div className="ripple-card rounded-2xl py-12 text-center text-xs text-zinc-500 dark:text-zinc-400">
              No matching vault items. Add a credential to enable blind{' '}
              <code className="rounded bg-zinc-100 px-1 py-0.5 text-zinc-700 dark:bg-white/[0.08] dark:text-zinc-200">
                vault.fill()
              </code>
              .
            </div>
          ) : (
            filtered.map((item) => {
              const pMeta = POLICY_META[item.policy];
              const isCopied = copiedId === item.id;
              return (
                <div
                  key={item.id}
                  className="ripple-card flex items-center justify-between gap-3 rounded-xl px-3.5 py-2.5"
                >
                  <div className="flex min-w-0 items-center gap-3">
                    <div className="flex h-8 w-8 shrink-0 items-center justify-center rounded-lg bg-zinc-50 text-zinc-700 dark:bg-white/[0.05] dark:text-zinc-300">
                      <OriginBrandIcon
                        origin={item.allowedOrigin}
                        label={item.label}
                        type={item.type}
                        size={17}
                      />
                    </div>
                    <div className="min-w-0">
                      <div className="flex items-center gap-1.5">
                        <span className="truncate text-[13px] font-medium text-zinc-900 dark:text-zinc-100">
                          {item.label}
                        </span>
                        <span
                          className={cn(
                            'inline-block h-1.5 w-1.5 rounded-full',
                            pMeta.dotClass,
                          )}
                          title={pMeta.label}
                        />
                      </div>
                      <div className="mt-0.5 flex items-center gap-2 truncate text-[11px] text-zinc-500 dark:text-zinc-400">
                        {item.usernameHint && (
                          <button
                            type="button"
                            onClick={() => handleCopyHint(item)}
                            className="inline-flex items-center gap-1 rounded px-1 py-0.5 hover:bg-zinc-100 hover:text-zinc-800 dark:hover:bg-white/[0.07] dark:hover:text-zinc-200 cursor-pointer"
                            title="Copy username / hint"
                          >
                            <span>{item.usernameHint}</span>
                            <AppIcon
                              icon={isCopied ? Tick02Icon : Copy01Icon}
                              size={11}
                              className={
                                isCopied
                                  ? 'text-emerald-600 dark:text-emerald-400'
                                  : ''
                              }
                            />
                          </button>
                        )}
                        <span className="inline-flex items-center gap-1 truncate font-mono text-[10px] text-zinc-400 dark:text-zinc-500">
                          <AppIcon icon={Globe02Icon} size={10} />
                          {item.allowedOrigin}
                        </span>
                      </div>
                    </div>
                  </div>

                  <div className="flex shrink-0 items-center gap-1.5">
                    <Select
                      className="h-7 text-[11px]"
                      value={item.policy}
                      onChange={(e) =>
                        handlePolicyChange(
                          item.id,
                          e.currentTarget.value as VaultAccessPolicy,
                        )
                      }
                    >
                      <option value="always_allow">Always Allow</option>
                      <option value="ask_every_time">Ask Every Time</option>
                      <option value="never">Never</option>
                    </Select>
                    <Button
                      variant="ghost"
                      size="icon"
                      className="text-zinc-400 hover:text-red-600"
                      onClick={() => handleDelete(item.id)}
                      title="Delete item"
                    >
                      <AppIcon icon={Delete02Icon} size={14} />
                    </Button>
                  </div>
                </div>
              );
            })
          )}
        </div>
      </div>
    </div>
  );
}
