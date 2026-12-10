import { HugeiconsIcon, type HugeiconsIconProps } from '@hugeicons/react';
import type { Icon as PhosphorIconType } from '@phosphor-icons/react';

export interface AppIconProps {
  /** Primary Hugeicons icon object from `@hugeicons/core-free-icons`. */
  icon?: HugeiconsIconProps['icon'];
  /** Fallback Phosphor icon component when a Hugeicons icon is unavailable. */
  fallback?: PhosphorIconType;
  size?: number;
  strokeWidth?: number;
  className?: string;
}

/**
 * Unified icon primitive: prefers Hugeicons and seamlessly falls back to
 * Phosphor Icons when a Hugeicons glyph is unavailable.
 */
export function AppIcon({
  icon,
  fallback: PhosphorFallback,
  size = 16,
  strokeWidth = 1.75,
  className,
}: AppIconProps) {
  if (icon) {
    return (
      <HugeiconsIcon
        icon={icon}
        size={size}
        strokeWidth={strokeWidth}
        className={className}
      />
    );
  }
  if (PhosphorFallback) {
    return (
      <PhosphorFallback
        size={size}
        weight="duotone"
        className={className}
      />
    );
  }
  return null;
}
