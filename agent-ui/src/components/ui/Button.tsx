import { cva, type VariantProps } from 'class-variance-authority';
import type { ComponentChildren, JSX } from 'preact';
import { cn } from '../../lib/utils';

const buttonVariants = cva(
  'bencho-tactile inline-flex items-center justify-center gap-1.5 whitespace-nowrap rounded-lg text-xs font-medium focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-zinc-900/20 dark:focus-visible:ring-white/20 disabled:pointer-events-none disabled:opacity-40 cursor-pointer select-none',
  {
    variants: {
      variant: {
        default:
          'bg-white text-zinc-800 border border-black/[0.09] hover:bg-zinc-50 hover:border-black/[0.15] dark:bg-[#22262e] dark:text-zinc-200 dark:border-white/[0.09] dark:hover:bg-[#2a2f39] dark:hover:border-white/[0.16]',
        primary:
          'bg-zinc-900 text-white border border-zinc-900 hover:bg-zinc-800 dark:bg-zinc-100 dark:text-zinc-900 dark:border-zinc-100 dark:hover:bg-white',
        secondary:
          'bg-zinc-100 text-zinc-700 border border-transparent hover:bg-zinc-200/75 hover:text-zinc-900 dark:bg-white/[0.07] dark:text-zinc-300 dark:hover:bg-white/[0.12] dark:hover:text-zinc-100',
        ghost:
          'bg-transparent text-zinc-500 border border-transparent hover:bg-black/[0.045] hover:text-zinc-900 dark:text-zinc-400 dark:hover:bg-white/[0.06] dark:hover:text-zinc-100',
        destructive:
          'bg-red-50 text-red-700 border border-red-200 hover:bg-red-100/80 dark:bg-red-500/15 dark:text-red-300 dark:border-red-500/25 dark:hover:bg-red-500/25',
        success:
          'bg-emerald-50 text-emerald-700 border border-emerald-200 hover:bg-emerald-100/80 dark:bg-emerald-500/15 dark:text-emerald-300 dark:border-emerald-500/25 dark:hover:bg-emerald-500/25',
      },
      size: {
        xs: 'h-6 px-2 text-[11px] rounded-md',
        sm: 'h-7 px-2.5 text-xs',
        md: 'h-8 px-3 text-xs',
        lg: 'h-9 px-4 text-[13px] rounded-xl',
        icon: 'h-7 w-7 p-0 rounded-lg',
      },
    },
    defaultVariants: {
      variant: 'default',
      size: 'sm',
    },
  },
);

export interface ButtonProps
  extends Omit<JSX.HTMLAttributes<HTMLButtonElement>, 'size'>,
    VariantProps<typeof buttonVariants> {
  children?: ComponentChildren;
  type?: 'button' | 'submit' | 'reset';
  disabled?: boolean;
}

export function Button({
  className,
  variant,
  size,
  type = 'button',
  ...props
}: ButtonProps) {
  return (
    <button
      type={type}
      className={cn(buttonVariants({ variant, size }), className)}
      {...props}
    />
  );
}
