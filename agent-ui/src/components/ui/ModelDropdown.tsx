import {
  ArrowDown01Icon,
  Search01Icon,
  Tick02Icon,
} from '@hugeicons/core-free-icons';
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { cn } from '../../lib/utils';
import type { ProviderAuthStatus, ProviderId } from '../../types';
import { ProviderBrandIcon } from './BrandIcon';
import { AppIcon } from './Icon';

export interface ModelOption {
  id: string;
  provider: ProviderId;
  label: string;
  tier?: string;
  model?: string;
  isNew?: boolean;
  extra?: boolean;
}

const MODEL_OPTIONS: ModelOption[] = [
  {
    id: 'sonnet-5-5',
    provider: 'claude-code',
    label: 'Sonnet 5.5',
    model: 'claude-sonnet-5-5',
    isNew: true,
  },
  {
    id: 'opus-5-5',
    provider: 'claude-code',
    label: 'Opus 5.5',
    model: 'claude-opus-5-5',
  },
  {
    id: 'fable-5-2',
    provider: 'claude-code',
    label: 'Fable 5.2',
    model: 'claude-fable-5-2',
  },
  {
    id: 'sol-6-2',
    provider: 'codex',
    label: '6.2 Sol',
    tier: 'High',
    model: 'gpt-6.2-sol',
    isNew: true,
  },
  {
    id: 'neon-4',
    provider: 'antigravity',
    label: '4 Neon',
    model: 'gemini-4-neon',
  },
  {
    id: 'opencode-default',
    provider: 'opencode',
    label: 'OpenCode',
  },
  {
    id: 'haiku-5-5',
    provider: 'claude-code',
    label: 'Haiku 5.5',
    model: 'claude-haiku-5-5',
    extra: true,
  },
  {
    id: 'astra-6',
    provider: 'codex',
    label: '6 Astra',
    tier: 'High',
    model: 'gpt-6-astra',
    extra: true,
  },
  {
    id: 'terra-6-1',
    provider: 'codex',
    label: '6.1 Terra',
    tier: 'Medium',
    model: 'gpt-6.1-terra',
    extra: true,
  },
  {
    id: 'carbon-4',
    provider: 'antigravity',
    label: '4 Carbon',
    model: 'gemini-4-carbon',
    extra: true,
  },
  {
    id: 'hydrogen-4',
    provider: 'antigravity',
    label: '4 Hydrogen',
    model: 'gemini-4-hydrogen',
    extra: true,
  },
  {
    id: 'flash-3-8',
    provider: 'antigravity',
    label: '3.8 Flash',
    model: 'gemini-3.8-flash',
    extra: true,
  },
];

interface ModelDropdownProps {
  provider: ProviderId;
  selectedModel?: string;
  onSelect: (provider: ProviderId, model?: string) => void;
  authStatuses: ProviderAuthStatus[];
  placement?: 'top' | 'bottom';
}

/**
 * Bencho-inspired custom model & provider dropdown with search,
 * neutral monochrome brand icons, checkmarks, and More Models expansion.
 */
export function ModelDropdown({
  provider,
  selectedModel,
  onSelect,
  authStatuses,
  placement = 'bottom',
}: ModelDropdownProps) {
  const [open, setOpen] = useState(false);
  const [search, setSearch] = useState('');
  const [showMore, setShowMore] = useState(false);
  const containerRef = useRef<HTMLDivElement>(null);

  useEffect(() => {
    if (!open) return;
    const onPointerDown = (e: PointerEvent) => {
      if (
        containerRef.current &&
        !containerRef.current.contains(e.target as Node)
      ) {
        setOpen(false);
      }
    };
    document.addEventListener('pointerdown', onPointerDown);
    return () => document.removeEventListener('pointerdown', onPointerDown);
  }, [open]);

  const activeOption = useMemo(() => {
    return (
      MODEL_OPTIONS.find(
        (o) =>
          o.provider === provider &&
          (selectedModel ? o.model === selectedModel : true),
      ) ?? MODEL_OPTIONS[0]
    );
  }, [provider, selectedModel]);

  const filtered = useMemo(() => {
    const q = search.trim().toLowerCase();
    return MODEL_OPTIONS.filter((opt) => {
      if (!showMore && !q && opt.extra) return false;
      if (!q) return true;
      return (
        opt.label.toLowerCase().includes(q) ||
        (opt.tier ?? '').toLowerCase().includes(q) ||
        (opt.model ?? '').toLowerCase().includes(q)
      );
    });
  }, [search, showMore]);

  return (
    <div ref={containerRef} className="relative">
      <button
        type="button"
        onClick={() => setOpen((v) => !v)}
        className="bencho-tactile inline-flex h-7 items-center gap-1.5 rounded-lg px-2 text-xs font-medium text-zinc-700 hover:bg-black/[0.045] hover:text-zinc-900 dark:text-zinc-300 dark:hover:bg-white/[0.06] dark:hover:text-zinc-100 cursor-pointer"
      >
        <ProviderBrandIcon
          provider={activeOption.provider}
          size={13}
          neutral
        />
        <span>{activeOption.label}</span>
        {activeOption.tier && (
          <span className="font-normal text-zinc-400 dark:text-zinc-500">
            {activeOption.tier}
          </span>
        )}
        <AppIcon
          icon={ArrowDown01Icon}
          size={12}
          className={cn(
            'text-zinc-400 dark:text-zinc-500 transition-transform duration-150',
            open && 'rotate-180',
          )}
        />
      </button>

      {open && (
        <div
          className={cn(
            'ripple-card absolute right-0 z-40 w-[290px] overflow-hidden rounded-2xl',
            placement === 'top' ? 'bottom-9' : 'top-9',
          )}
        >
          {/* Search Input */}
          <div className="flex items-center gap-2 border-b border-black/[0.06] dark:border-white/[0.07] px-3 py-2.5">
            <AppIcon
              icon={Search01Icon}
              size={13}
              className="shrink-0 text-zinc-400 dark:text-zinc-500"
            />
            <input
              type="text"
              autoFocus
              className="w-full bg-transparent text-xs text-zinc-900 placeholder:text-zinc-400 dark:text-zinc-100 dark:placeholder:text-zinc-500 focus:outline-none"
              placeholder="Search models"
              value={search}
              onChange={(e) => setSearch(e.currentTarget.value)}
              onKeyDown={(e) => {
                if (e.key === 'Escape') setOpen(false);
              }}
            />
          </div>

          {/* Model List */}
          <div className="max-h-60 overflow-y-auto p-1.5 space-y-0.5">
            {filtered.map((opt) => {
              const isSelected =
                opt.provider === activeOption.provider &&
                opt.id === activeOption.id;
              const auth = authStatuses.find(
                (s) => s.provider === opt.provider,
              );
              return (
                <button
                  key={opt.id}
                  type="button"
                  onClick={() => {
                    onSelect(opt.provider, opt.model);
                    setOpen(false);
                  }}
                  className={cn(
                    'bencho-tactile flex w-full items-center justify-between gap-2 rounded-lg px-2.5 py-1.5 text-left text-xs cursor-pointer',
                    isSelected
                      ? 'bg-zinc-100/90 text-zinc-900 dark:bg-white/[0.08] dark:text-zinc-100'
                      : 'text-zinc-700 hover:bg-zinc-50 hover:text-zinc-900 dark:text-zinc-300 dark:hover:bg-white/[0.05] dark:hover:text-zinc-100',
                  )}
                >
                  <span className="flex min-w-0 items-center gap-2">
                    <ProviderBrandIcon
                      provider={opt.provider}
                      size={13}
                      neutral
                    />
                    <span className="truncate font-medium">{opt.label}</span>
                    {opt.tier && (
                      <span className="truncate text-zinc-400 dark:text-zinc-500">
                        {opt.tier}
                      </span>
                    )}
                    {opt.isNew && (
                      <span className="rounded bg-blue-50 px-1.5 py-0.5 text-[9px] font-semibold tracking-wide text-blue-600 dark:bg-blue-500/15 dark:text-blue-300">
                        NEW
                      </span>
                    )}
                  </span>

                  <span className="flex shrink-0 items-center gap-1.5">
                    {auth?.authenticated && (
                      <span
                        className="h-1.5 w-1.5 rounded-full bg-emerald-500"
                        title="Authenticated"
                      />
                    )}
                    {isSelected && (
                      <AppIcon
                        icon={Tick02Icon}
                        size={13}
                        className="text-zinc-700 dark:text-zinc-200"
                      />
                    )}
                  </span>
                </button>
              );
            })}
          </div>

          {/* Footer */}
          <div className="border-t border-black/[0.06] bg-zinc-50/60 dark:border-white/[0.07] dark:bg-white/[0.02] px-3 py-2">
            <button
              type="button"
              onClick={() => setShowMore((v) => !v)}
              className="flex w-full items-center justify-between text-left text-[11.5px] font-medium text-zinc-500 hover:text-zinc-900 dark:text-zinc-400 dark:hover:text-zinc-100 cursor-pointer"
            >
              <span>{showMore ? 'Fewer Models' : 'More Models'}</span>
              <span className="text-zinc-400 dark:text-zinc-500">›</span>
            </button>
          </div>
        </div>
      )}
    </div>
  );
}
