import {
  ArcDark,
  Bing,
  BraveBrowser,
  Chrome,
  ClaudeAI,
  Discord,
  DuckDuckGo,
  Edge,
  Figma,
  Firefox,
  Gemini,
  GitHubDark,
  Gmail,
  Google,
  GoogleCalendar,
  GoogleDrive,
  GoogleMeet,
  Linear,
  Notion,
  OpenAIDark,
  Opera,
  PerplexityAI,
  Reddit,
  Safari,
  Slack,
  Spotify,
  Trello,
  Vivaldi,
  WhatsApp,
  XDark,
  YouTube,
  ZenBrowserDark,
} from '@ridemountainpig/svgl-react';
import type { ComponentType } from 'preact';

type Svg = ComponentType<{ width?: number; height?: number; className?: string }>;

const BROWSERS: Array<[RegExp, Svg]> = [
  [/arc/i, ArcDark],
  [/brave/i, BraveBrowser],
  [/chrom/i, Chrome],
  [/safari/i, Safari],
  [/firefox/i, Firefox],
  [/edge/i, Edge],
  [/opera/i, Opera],
  [/vivaldi/i, Vivaldi],
  [/zen/i, ZenBrowserDark],
];

const SITES: Array<[RegExp, Svg]> = [
  [/mail\.google\./, Gmail],
  [/calendar\.google\./, GoogleCalendar],
  [/drive\.google\./, GoogleDrive],
  [/meet\.google\./, GoogleMeet],
  [/gemini\.google\./, Gemini],
  [/github\.com/, GitHubDark],
  [/linear\.app/, Linear],
  [/notion\.(so|com)/, Notion],
  [/slack\.com/, Slack],
  [/figma\.com/, Figma],
  [/youtube\.com/, YouTube],
  [/discord\.com/, Discord],
  [/trello\.com/, Trello],
  [/reddit\.com/, Reddit],
  [/spotify\.com/, Spotify],
  [/whatsapp\.com/, WhatsApp],
  [/claude\.ai/, ClaudeAI],
  [/perplexity\.ai/, PerplexityAI],
  [/chatgpt\.com|chat\.openai\.com/, (props) => <OpenAIDark viewBox="102 102 407 407" {...props} />],
  [/(^|\.)x\.com|twitter\.com/, XDark],
  [/google\.com/, Google],
];

const ENGINES: Array<[RegExp, Svg]> = [
  [/google/i, Google],
  [/duck/i, DuckDuckGo],
  [/bing/i, Bing],
  [/perplexity/i, PerplexityAI],
  [/brave/i, BraveBrowser],
];

function pick(table: Array<[RegExp, Svg]>, key: string): Svg | undefined {
  return table.find(([re]) => re.test(key))?.[1];
}

function Monogram({ label, size }: { label: string; size: number }) {
  return (
    <span
      class="ob-monogram"
      style={{ width: size, height: size, fontSize: Math.round(size * 0.46) }}
    >
      {label.trim().charAt(0).toUpperCase() || '·'}
    </span>
  );
}

export function BrowserLogo({ name, size = 28 }: { name: string; size?: number }) {
  const Icon = pick(BROWSERS, name);
  return Icon ? <Icon width={size} height={size} /> : <Monogram label={name} size={size} />;
}

export function EngineLogo({ name, iconURL, size = 18 }: { name: string; iconURL?: string; size?: number }) {
  const Icon = pick(ENGINES, name);
  if (Icon) return <Icon width={size} height={size} />;
  if (iconURL) return <img src={iconURL} width={size} height={size} alt="" />;
  return <Monogram label={name} size={size} />;
}

/**
 * Brand mark for a site. Known brands use svgl; anything else asks the
 * browser's favicon cache (chrome://favicon2, filled by the history import)
 * and falls back to a monogram.
 */
export function SiteLogo({ url, title, size = 30, native }: { url: string; title: string; size?: number; native: boolean }) {
  let host = '';
  try {
    host = new URL(url).hostname;
  } catch {
    /* keep empty */
  }
  const Icon = pick(SITES, host);
  if (Icon) return <Icon width={size} height={size} />;
  if (native) {
    const src = `chrome://favicon2/?size=64&scaleFactor=2x&allowGoogleServerFallback=0&pageUrl=${encodeURIComponent(url)}`;
    return <img src={src} width={size} height={size} alt="" class="ob-favicon" />;
  }
  return <Monogram label={title || host} size={size} />;
}

export function siteLabel(site: { url: string; title: string }): string {
  const t = site.title.split(/\s[-–|·]\s/)[0].replace(/^Google (?=\w)/, '').trim();
  if (t && t.length <= 18) return t;
  try {
    return new URL(site.url).hostname.replace(/^www\./, '');
  } catch {
    return t;
  }
}
