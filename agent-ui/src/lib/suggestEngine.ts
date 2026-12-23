export type SuggestionKind = 'search' | 'chat' | 'url' | 'autocomplete';

export interface SuggestionItem {
  id: string;
  kind: SuggestionKind;
  label: string;
  badge?: string;
  shortcut?: string;
}

const RECENT_KEY = 'ripple_recent_searches';
const MAX_RECENT = 20;

const CHAT_PREFIX_RE =
  /^(what|why|how|who|when|where|which|can|could|should|would|is|are|do|does|did|explain|summarize|write|draft|compare|help|fix|debug|create|make|build|translate|tell me|give me|find me|list)\b/i;

export function looksLikeUrl(q: string): boolean {
  const s = q.trim();
  if (!s || s.includes(' ')) return false;
  return /^https?:\/\//i.test(s) || /^[^\s]+\.[^\s]{2,}$/.test(s);
}

export function toTargetUrl(q: string): string {
  const s = q.trim();
  if (/^https?:\/\//i.test(s)) return s;
  if (/^[^\s]+\.[^\s]{2,}$/.test(s)) return `https://${s}`;
  return `https://www.google.com/search?q=${encodeURIComponent(s)}`;
}

export function looksLikeChatIntent(q: string, hasContext: boolean): boolean {
  const s = q.trim();
  if (!s) return true;
  if (hasContext) return true;
  if (looksLikeUrl(s)) return false;
  if (s.endsWith('?')) return true;
  const words = s.split(/\s+/).filter(Boolean);
  if (words.length >= 4) return true;
  return CHAT_PREFIX_RE.test(s);
}

export function getRecentSearches(): string[] {
  try {
    const raw = localStorage.getItem(RECENT_KEY);
    if (!raw) return [];
    const parsed = JSON.parse(raw);
    return Array.isArray(parsed)
      ? parsed.filter((x): x is string => typeof x === 'string')
      : [];
  } catch {
    return [];
  }
}

export function saveRecentSearch(q: string): void {
  const s = q.trim();
  if (!s) return;
  try {
    const next = [s, ...getRecentSearches().filter((x) => x !== s)].slice(
      0,
      MAX_RECENT,
    );
    localStorage.setItem(RECENT_KEY, JSON.stringify(next));
  } catch {
    // Ignore storage quota errors
  }
}

export function getLocalAutocomplete(q: string): string[] {
  const lower = q.trim().toLowerCase();
  if (!lower) return [];
  const recent = getRecentSearches();
  const prefix: string[] = [];
  const contains: string[] = [];
  for (const item of recent) {
    const il = item.toLowerCase();
    if (il === lower) continue;
    if (il.startsWith(lower)) {
      prefix.push(item);
    } else if (il.includes(lower)) {
      contains.push(item);
    }
  }
  return [...prefix, ...contains].slice(0, 5);
}

export async function fetchAutocompleteSuggestions(
  q: string,
  signal?: AbortSignal,
): Promise<string[]> {
  const trimmed = q.trim();
  if (!trimmed || looksLikeUrl(trimmed)) return [];

  const local = getLocalAutocomplete(trimmed);
  const results = new Set<string>(local);

  // Try Chromium history API if running inside chrome://newtab / extension context
  const winChrome = (
    window as unknown as {
      chrome?: {
        history?: {
          search?: (
            query: { text: string; maxResults?: number },
            cb: (items: Array<{ title?: string; url?: string }>) => void,
          ) => void;
        };
      };
    }
  ).chrome;

  if (winChrome?.history?.search) {
    try {
      const historyItems = await new Promise<string[]>((resolve) => {
        winChrome.history!.search!(
          { text: trimmed, maxResults: 5 },
          (items) => {
            resolve(
              (items ?? [])
                .map((i) => i.title || i.url || '')
                .filter(
                  (t) =>
                    t.length > 0 &&
                    t.toLowerCase() !== trimmed.toLowerCase(),
                ),
            );
          },
        );
      });
      for (const h of historyItems) {
        if (results.size >= 6) break;
        results.add(h);
      }
    } catch {
      // Ignore
    }
  }

  // Try Google Suggest API for live web autocomplete
  try {
    const res = await fetch(
      `https://suggestqueries.google.com/complete/search?client=chrome&q=${encodeURIComponent(trimmed)}`,
      { signal },
    );
    if (res.ok) {
      const data = (await res.json()) as unknown[];
      if (Array.isArray(data) && Array.isArray(data[1])) {
        for (const s of data[1]) {
          if (typeof s === 'string' && s.toLowerCase() !== trimmed.toLowerCase()) {
            results.add(s);
            if (results.size >= 6) break;
          }
        }
      }
    }
  } catch {
    // Offline, CORS, or aborted — fall back to local suggestions
  }

  return Array.from(results).slice(0, 5);
}

export function buildSuggestions(
  q: string,
  autocomplete: string[],
  hasContext: boolean,
): SuggestionItem[] {
  const trimmed = q.trim();
  if (!trimmed) return [];

  const isUrl = looksLikeUrl(trimmed);
  const chatFirst = looksLikeChatIntent(trimmed, hasContext);

  const primarySearch: SuggestionItem = isUrl
    ? {
        id: 'open-url',
        kind: 'url',
        label: trimmed,
        badge: 'Open URL',
        shortcut: '⇧⌘↩',
      }
    : {
        id: 'google',
        kind: 'search',
        label: trimmed,
        badge: 'Google',
        shortcut: '⇧⌘↩',
      };

  const primaryChat: SuggestionItem = {
    id: 'chat',
    kind: 'chat',
    label: trimmed,
    badge: 'Chat',
    shortcut: '^⌘↩',
  };

  const list: SuggestionItem[] = chatFirst
    ? [primaryChat, primarySearch]
    : [primarySearch, primaryChat];

  if (!isUrl) {
    for (const s of autocomplete) {
      list.push({
        id: `auto-${s}`,
        kind: 'autocomplete',
        label: s,
      });
    }
  }

  return list;
}
