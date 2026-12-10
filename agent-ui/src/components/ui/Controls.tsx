import type { JSX } from 'preact';
import { cn } from '../../lib/utils';

export function Input({
  className,
  ...props
}: JSX.HTMLAttributes<HTMLInputElement> & {
  type?: string;
  value?: string;
  placeholder?: string;
}) {
  return (
    <input
      className={cn(
        'h-8 w-full rounded-lg border border-black/[0.09] bg-white px-2.5 text-xs text-zinc-900 placeholder:text-zinc-400 transition-colors focus:border-zinc-400 focus:outline-none focus:ring-2 focus:ring-zinc-900/[0.07] dark:border-white/[0.09] dark:bg-[#14161a] dark:text-zinc-100 dark:placeholder:text-zinc-500 dark:focus:border-white/25 dark:focus:ring-white/[0.08]',
        className,
      )}
      {...props}
    />
  );
}

export function Select({
  className,
  ...props
}: JSX.HTMLAttributes<HTMLSelectElement> & {
  value?: string;
}) {
  return (
    <select
      className={cn(
        'h-7 rounded-lg border border-black/[0.08] bg-white px-2 text-xs text-zinc-700 transition-colors hover:border-black/[0.15] focus:border-zinc-400 focus:outline-none cursor-pointer dark:border-white/[0.09] dark:bg-[#1c1f25] dark:text-zinc-200 dark:hover:border-white/20 dark:focus:border-white/25',
        className,
      )}
      {...props}
    />
  );
}

export function Switch({
  checked,
  onCheckedChange,
  label,
}: {
  checked: boolean;
  onCheckedChange: (checked: boolean) => void;
  label?: string;
}) {
  return (
    <button
      type="button"
      role="switch"
      aria-checked={checked}
      onClick={() => onCheckedChange(!checked)}
      className="bencho-tactile inline-flex items-center gap-1.5 rounded-full px-2 py-1 text-xs text-zinc-600 hover:bg-black/[0.04] hover:text-zinc-900 dark:text-zinc-400 dark:hover:bg-white/[0.06] dark:hover:text-zinc-100 cursor-pointer"
    >
      <span
        className={cn(
          'relative inline-flex h-4 w-7 shrink-0 items-center rounded-full transition-colors duration-200',
          checked
            ? 'bg-zinc-900 dark:bg-zinc-100'
            : 'bg-zinc-300 dark:bg-zinc-700',
        )}
      >
        <span
          className={cn(
            'inline-block h-3 w-3 rounded-full bg-white dark:bg-zinc-900 transition-transform duration-200 ease-[cubic-bezier(0.22,1,0.36,1)]',
            checked ? 'translate-x-3.5' : 'translate-x-0.5',
          )}
        />
      </span>
      {label && <span className="font-medium">{label}</span>}
    </button>
  );
}
