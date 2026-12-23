import {
  AppleDark,
  AppleLight,
  ClaudeAI,
  Figma,
  GitHubDark,
  GitHubLight,
  Google,
  GoogleAntigravity,
  Linear,
  Notion,
  OpenAIDark,
  OpenAILight,
  OpenCodeDark,
  OpenCodeLight,
  Slack,
  Stripe,
  Supabase,
  VercelDark,
  VercelLight,
} from '@ridemountainpig/svgl-react';
import {
  CommandLineIcon,
  CreditCardIcon,
  Key01Icon,
  UserIcon,
} from '@hugeicons/core-free-icons';
import { Waves } from '@phosphor-icons/react';
import { cn } from '../../lib/utils';
import type { ProviderId, VaultItemType } from '../../types';
import { AppIcon } from './Icon';

/**
 * Renders the official brand SVG for each BYOS agent provider via `svgl-react`,
 * automatically switching between Light and Dark SVG variants.
 * Never applies box-shadow around brand/model icons.
 */
export function ProviderBrandIcon({
  provider,
  size = 15,
  neutral = false,
  className,
}: {
  provider: ProviderId;
  size?: number;
  neutral?: boolean;
  className?: string;
}) {
  const cls = cn(
    'shrink-0 shadow-none',
    neutral && 'grayscale opacity-75 dark:opacity-80',
    className,
  );
  switch (provider) {
    case 'ripple':
      return <Waves size={size} weight="bold" className={cn(cls, 'text-blue-500')} />;
    case 'opencode':
      return (
        <>
          <OpenCodeLight
            width={size}
            height={size}
            className={cn(cls, 'dark:hidden')}
          />
          <OpenCodeDark
            width={size}
            height={size}
            className={cn(cls, 'hidden dark:block')}
          />
        </>
      );
    case 'codex':
      return (
        <>
          <OpenAILight
            width={size}
            height={size}
            viewBox="104 104 403 403"
            className={cn(cls, 'dark:hidden')}
          />
          <OpenAIDark
            width={size}
            height={size}
            viewBox="104 104 403 403"
            className={cn(cls, 'hidden dark:block')}
          />
        </>
      );
    case 'antigravity':
      return <GoogleAntigravity width={size} height={size} className={cls} />;
  }
}

const ORIGIN_BRAND_MAP: Array<{
  match: RegExp;
  render: (size: number, cls: string) => preact.JSX.Element;
}> = [
  {
    match: /github\.com/i,
    render: (s, c) => (
      <>
        <GitHubLight width={s} height={s} className={cn(c, 'dark:hidden')} />
        <GitHubDark
          width={s}
          height={s}
          className={cn(c, 'hidden dark:block')}
        />
      </>
    ),
  },
  {
    match: /claude\.ai|anthropic\.com/i,
    render: (s, c) => <ClaudeAI width={s} height={s} className={c} />,
  },
  {
    match: /openai\.com|chatgpt\.com/i,
    render: (s, c) => (
      <>
        <OpenAILight
          width={s}
          height={s}
          viewBox="104 104 403 403"
          className={cn(c, 'dark:hidden')}
        />
        <OpenAIDark
          width={s}
          height={s}
          viewBox="104 104 403 403"
          className={cn(c, 'hidden dark:block')}
        />
      </>
    ),
  },
  {
    match: /google\.com/i,
    render: (s, c) => <Google width={s} height={s} className={c} />,
  },
  {
    match: /stripe\.com/i,
    render: (s, c) => <Stripe width={s} height={s} className={c} />,
  },
  {
    match: /linear\.app/i,
    render: (s, c) => <Linear width={s} height={s} className={c} />,
  },
  {
    match: /figma\.com/i,
    render: (s, c) => <Figma width={s} height={s} className={c} />,
  },
  {
    match: /notion\.(so|site)/i,
    render: (s, c) => <Notion width={s} height={s} className={c} />,
  },
  {
    match: /slack\.com/i,
    render: (s, c) => <Slack width={s} height={s} className={c} />,
  },
  {
    match: /vercel\.com/i,
    render: (s, c) => (
      <>
        <VercelLight width={s} height={s} className={cn(c, 'dark:hidden')} />
        <VercelDark
          width={s}
          height={s}
          className={cn(c, 'hidden dark:block')}
        />
      </>
    ),
  },
  {
    match: /supabase\.(com|co)/i,
    render: (s, c) => <Supabase width={s} height={s} className={c} />,
  },
  {
    match: /apple\.com|icloud\.com/i,
    render: (s, c) => (
      <>
        <AppleLight width={s} height={s} className={cn(c, 'dark:hidden')} />
        <AppleDark
          width={s}
          height={s}
          className={cn(c, 'hidden dark:block')}
        />
      </>
    ),
  },
];

function fallbackTypeIcon(type: VaultItemType) {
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

/**
 * Renders the site brand SVG from `svgl-react` when matched by origin/label,
 * falling back to Hugeicons by item type — always without box-shadow.
 */
export function OriginBrandIcon({
  origin,
  label,
  type,
  size = 18,
  className,
}: {
  origin: string;
  label?: string;
  type: VaultItemType;
  size?: number;
  className?: string;
}) {
  const cls = cn('shrink-0 shadow-none', className);
  const haystack = `${origin} ${label ?? ''}`;
  const matched = ORIGIN_BRAND_MAP.find((entry) => entry.match.test(haystack));
  if (matched) {
    return matched.render(size, cls);
  }
  return <AppIcon icon={fallbackTypeIcon(type)} size={size} className={cls} />;
}
