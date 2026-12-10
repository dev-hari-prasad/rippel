import { useEffect, useRef, useState } from 'preact/hooks';
import { cn } from '../../lib/utils';

interface UsageLimitsRingProps {
  inputTokens: number;
  outputTokens: number;
  cachedTokens: number;
  placement?: 'top' | 'bottom';
}

/**
 * Compact circular usage ring + light/dark usage limits popover
 * (no box-shadow, crisp hairline border).
 */
export function UsageLimitsRing({
  inputTokens,
  outputTokens,
  cachedTokens,
  placement = 'bottom',
}: UsageLimitsRingProps) {
  const [open, setOpen] = useState(false);
  const ref = useRef<HTMLDivElement>(null);

  useEffect(() => {
    if (!open) return;
    const onPointerDown = (e: PointerEvent) => {
      if (ref.current && !ref.current.contains(e.target as Node)) {
        setOpen(false);
      }
    };
    document.addEventListener('pointerdown', onPointerDown);
    return () => document.removeEventListener('pointerdown', onPointerDown);
  }, [open]);

  const total = inputTokens + outputTokens;
  const fiveHourPct = Math.min(
    100,
    Math.max(8, Math.round((total / 200_000) * 100)),
  );
  const weeklyPct = Math.min(
    100,
    Math.max(14, Math.round((total / 1_000_000) * 100) + 14),
  );

  const radius = 6.5;
  const circumference = 2 * Math.PI * radius;
  const dashOffset = circumference * (1 - weeklyPct / 100);

  return (
    <div ref={ref} className="relative">
      <button
        type="button"
        onClick={() => setOpen((v) => !v)}
        className="bencho-tactile flex h-7 w-7 items-center justify-center rounded-lg hover:bg-black/[0.045] dark:hover:bg-white/[0.06] cursor-pointer"
        title="Usage limits"
      >
        <svg width="17" height="17" viewBox="0 0 18 18" fill="none">
          <circle
            cx="9"
            cy="9"
            r={radius}
            className="stroke-black/[0.12] dark:stroke-white/[0.14]"
            strokeWidth="2.2"
          />
          <circle
            cx="9"
            cy="9"
            r={radius}
            className="stroke-zinc-700 dark:stroke-zinc-200"
            strokeWidth="2.2"
            strokeLinecap="round"
            strokeDasharray={circumference}
            strokeDashoffset={dashOffset}
            transform="rotate(-90 9 9)"
          />
        </svg>
      </button>

      {open && (
        <div
          className={cn(
            'ripple-card absolute left-0 z-40 w-72 rounded-2xl p-3.5',
            placement === 'top' ? 'bottom-9' : 'top-9',
          )}
        >
          <div className="mb-3 flex items-center justify-between text-xs">
            <span className="font-medium text-zinc-500 dark:text-zinc-400">
              Your usage limits
            </span>
            <span className="font-mono text-[11px] text-zinc-700 dark:text-zinc-300">
              {total.toLocaleString()} tok
              {cachedTokens > 0
                ? ` · ${cachedTokens.toLocaleString()} cached`
                : ''}
            </span>
          </div>

          <div className="space-y-3">
            <div>
              <div className="mb-1.5 flex items-center justify-between text-xs">
                <span className="font-medium text-zinc-900 dark:text-zinc-100">
                  5-hour limit
                </span>
                <span className="text-[11px] text-zinc-400 dark:text-zinc-500">
                  Resets in 4h{' '}
                  <span className="font-medium text-zinc-700 dark:text-zinc-300">
                    {fiveHourPct}%
                  </span>
                </span>
              </div>
              <div className="h-1.5 w-full overflow-hidden rounded-full bg-zinc-100 dark:bg-white/[0.08]">
                <div
                  className="h-full rounded-full bg-zinc-800 dark:bg-zinc-200 transition-all duration-300"
                  style={{ width: `${fiveHourPct}%` }}
                />
              </div>
            </div>

            <div>
              <div className="mb-1.5 flex items-center justify-between text-xs">
                <span className="font-medium text-zinc-900 dark:text-zinc-100">
                  Weekly · all models
                </span>
                <span className="text-[11px] text-zinc-400 dark:text-zinc-500">
                  Resets Sat{' '}
                  <span className="font-medium text-zinc-700 dark:text-zinc-300">
                    {weeklyPct}%
                  </span>
                </span>
              </div>
              <div className="h-1.5 w-full overflow-hidden rounded-full bg-zinc-100 dark:bg-white/[0.08]">
                <div
                  className="h-full rounded-full bg-zinc-600 dark:bg-zinc-400 transition-all duration-300"
                  style={{ width: `${weeklyPct}%` }}
                />
              </div>
            </div>
          </div>
        </div>
      )}
    </div>
  );
}
