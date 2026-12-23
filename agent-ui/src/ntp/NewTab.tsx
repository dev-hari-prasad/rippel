import {
  Add01Icon,
  ArrowDown01Icon,
  ArrowRight01Icon,
  ArrowUp02Icon,
  BrowserIcon,
  CheckmarkCircle02Icon,
  Cancel01Icon,
  Clock01Icon,
  File01Icon,
  Folder01Icon,
  Loading03Icon,
  Message01Icon,
  Search01Icon,
  RepeatIcon,
  ShieldUserIcon,
  Tick02Icon,
} from '@hugeicons/core-free-icons';
import {
  GitHubDark,
  GitHubLight,
  Gmail,
  GoogleCalendar,
  Linear,
  Notion,
  Slack,
} from '@ridemountainpig/svgl-react';
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { AppIcon } from '../components/ui/Icon';
import {
  buildSuggestions,
  fetchAutocompleteSuggestions,
  saveRecentSearch,
  toTargetUrl,
  type SuggestionItem,
} from '../lib/suggestEngine';
import type { AgentEvent, ProviderId, ThreadMetadata } from '../types';
import './ntp.css';

// Ripple's New Tab page, modelled on Aside's: a quiet canvas, one composer
// (Search / Ask, Tab to switch, Project and "Ask first" under it), then the
// work itself as Tasks and Routines cards with live status, steps and results.

const ENV = (import.meta as unknown as { env?: Record<string, string> }).env;
const RPC_URL = ENV?.VITE_RIPPLE_RPC_URL ?? '/rpc';
const DEV_TOKEN = ENV?.VITE_RIPPLE_RPC_TOKEN ?? '';

type Tab = 'tasks' | 'history' | 'routines';
type Chip = { kind: 'file' | 'tab'; label: string; url?: string };
type Effort = 'Low' | 'Medium' | 'High';

interface OpenTab {
  id: string;
  title: string;
  url: string;
  domain: string;
}

interface NtpModelOption {
  id: string;
  label: string;
  provider: ProviderId;
  model?: string;
}

const NTP_MODELS: NtpModelOption[] = [
  { id: 'ripple-auto', label: 'Ripple Auto', provider: 'ripple' },
  { id: 'ripple-chatgpt', label: 'ChatGPT plan', provider: 'ripple', model: 'chatgpt' },
  { id: 'sol-6-2', label: '6.2 Sol', provider: 'codex', model: 'gpt-6.2-sol' },
  { id: 'neon-4', label: '4 Neon', provider: 'antigravity', model: 'gemini-4-neon' },
  { id: 'opencode-default', label: 'OpenCode', provider: 'opencode' },
];

const EFFORTS: Effort[] = ['Low', 'Medium', 'High'];

function readJson<T>(key: string, fallback: T): T {
  try {
    return JSON.parse(localStorage.getItem(key) ?? '') as T;
  } catch {
    return fallback;
  }
}

function dayLabel(ts: number) {
  const d = new Date(ts);
  const today = new Date();
  const y = new Date();
  y.setDate(today.getDate() - 1);
  if (d.toDateString() === today.toDateString()) return 'Today';
  if (d.toDateString() === y.toDateString()) return 'Yesterday';
  return d.toLocaleDateString(undefined, { month: 'long', day: 'numeric' });
}

interface TaskCard {
  thread: ThreadMetadata;
  status: 'working' | 'needs-ok' | 'done';
  startedAt: number;
  steps: string[];
  summary: string;
}

const EXAMPLES = [
  { title: 'Book a table for two', body: 'Find somewhere good nearby for Friday 8 PM and hold it. I’ll confirm before anything is booked.' },
  { title: 'Daily briefing', body: 'Every morning, summarise my unread email, today’s calendar and anything trending in my field.' },
  { title: 'Compare and decide', body: 'Compare the three best noise-cancelling headphones under $300 and pick one for me.' },
];

interface RoutineExample {
  schedule: string;
  title: string;
  body: string;
  renderIcons: () => preact.JSX.Element;
}

const ROUTINE_EXAMPLES: RoutineExample[] = [
  {
    schedule: 'Weekdays · 9 AM',
    title: 'Inbox & calendar brief',
    body: 'Every weekday at 9 AM, summarize my unread Gmail and today’s Google Calendar events.',
    renderIcons: () => (
      <span class="ntp-example-icons">
        <Gmail width={14} height={14} />
        <GoogleCalendar width={14} height={14} />
      </span>
    ),
  },
  {
    schedule: 'Daily · 10 AM',
    title: 'GitHub PR & Linear triage',
    body: 'Every morning at 10 AM, list open GitHub PRs waiting on my review and new Linear issues.',
    renderIcons: () => (
      <span class="ntp-example-icons">
        <GitHubLight width={14} height={14} class="ntp-icon-light" />
        <GitHubDark width={14} height={14} class="ntp-icon-dark" />
        <Linear width={14} height={14} />
      </span>
    ),
  },
  {
    schedule: 'Fridays · 4 PM',
    title: 'Weekly Slack to Notion wrap',
    body: 'Every Friday at 4 PM, turn this week’s Slack highlights into a concise Notion summary.',
    renderIcons: () => (
      <span class="ntp-example-icons">
        <Slack width={14} height={14} />
        <Notion width={14} height={14} />
      </span>
    ),
  },
];

function ago(ts: number) {
  const s = Math.max(1, Math.round((Date.now() - ts) / 1000));
  if (s < 60) return 'just now';
  const m = Math.round(s / 60);
  if (m < 60) return `${m} min ago`;
  const h = Math.round(m / 60);
  if (h < 24) return h === 1 ? 'an hour ago' : `${h} hours ago`;
  const d = Math.round(h / 24);
  return d === 1 ? 'yesterday' : `${d} days ago`;
}

function duration(ms: number) {
  const s = Math.max(1, Math.round(ms / 1000));
  return s < 60 ? `${s}s` : `${Math.floor(s / 60)}m ${s % 60}s`;
}

function toUrl(q: string) {
  if (/^https?:\/\//i.test(q)) return q;
  if (/^[^\s]+\.[^\s]{2,}$/.test(q)) return `https://${q}`;
  return `https://www.google.com/search?q=${encodeURIComponent(q)}`;
}

function summarise(thread: ThreadMetadata, events: AgentEvent[]): TaskCard {
  const last = events[events.length - 1];
  const pendingOk = events.some(
    (e) =>
      e.type === 'tool.approval_required' &&
      !events.some((r) => r.type === 'tool.result' && r.callId === e.callId),
  );
  const status: TaskCard['status'] = pendingOk
    ? 'needs-ok'
    : last && last.type !== 'turn.completed'
      ? 'working'
      : 'done';
  const steps = events
    .filter((e) => e.type === 'tool.call')
    .slice(-3)
    .map((e) => e.action || e.toolName || 'Working');
  const text = events
    .filter((e) => e.type === 'message.delta')
    .map((e) => e.delta ?? '')
    .join('')
    .replace(/\s+/g, ' ')
    .trim();
  const start = events.find((e) => e.type === 'turn.start');
  return {
    thread,
    status,
    startedAt: start?.timestamp ?? thread.updatedAt,
    steps,
    summary: text.slice(0, 180),
  };
}

function RippleMark() {
  return (
    <svg class="ntp-mark" viewBox="0 0 32 32" fill="none" aria-hidden="true">
      <circle cx="16" cy="16" r="3.2" fill="currentColor" />
      <circle cx="16" cy="16" r="8" stroke="currentColor" stroke-width="1.6" opacity="0.55" />
      <circle cx="16" cy="16" r="13" stroke="currentColor" stroke-width="1.6" opacity="0.25" />
    </svg>
  );
}

export default function NewTab() {
  const [askFirst, setAskFirst] = useState(
    () => localStorage.getItem('ripple_ntp_ask_first') !== '0',
  );
  const [tab, setTab] = useState<Tab>(() =>
    window.location.hash === '#history' ? 'history' : 'tasks',
  );
  const [history, setHistory] = useState<ThreadMetadata[]>([]);
  const [historyQuery, setHistoryQuery] = useState('');
  const [chips, setChips] = useState<Chip[]>([]);
  const [autocomplete, setAutocomplete] = useState<string[]>([]);
  const [suggIndex, setSuggIndex] = useState(0);
  const [menu, setMenu] = useState<'none' | 'add' | 'tab' | 'project' | 'model'>('none');
  const [openTabs, setOpenTabs] = useState<OpenTab[]>([]);
  const [modelId, setModelId] = useState<string>(
    () => localStorage.getItem('ripple_ntp_model') || 'ripple-auto',
  );
  const [effort, setEffort] = useState<Effort>(() => {
    const saved = localStorage.getItem('ripple_ntp_effort');
    return saved === 'Low' || saved === 'Medium' || saved === 'High' ? saved : 'High';
  });
  const [newProject, setNewProject] = useState('');
  const [projects, setProjects] = useState<string[]>(() =>
    readJson<string[]>('ripple_custom_folders', []),
  );
  const [project, setProject] = useState<string>(
    () => localStorage.getItem('ripple_ntp_project') ?? '',
  );
  const [online, setOnline] = useState<boolean | null>(null);
  const [connectOpen, setConnectOpen] = useState(false);
  const [tokenDraft, setTokenDraft] = useState('');
  const fileRef = useRef<HTMLInputElement>(null);
  const menuRef = useRef<HTMLDivElement>(null);
  const [text, setText] = useState('');
  const [busy, setBusy] = useState(false);
  const [cards, setCards] = useState<TaskCard[] | null>(null);
  const [, tick] = useState(0);
  const inputRef = useRef<HTMLTextAreaElement>(null);

  const token = DEV_TOKEN || localStorage.getItem('ripple_rpc_token') || '';
  const headers = useMemo(
    () => ({ 'Content-Type': 'application/json', Authorization: `Bearer ${token}` }),
    [token],
  );

  useEffect(() => {
    document.title = 'New Tab';
    const t = setInterval(() => tick((n) => n + 1), 1000);
    return () => clearInterval(t);
  }, []);
  useEffect(() => localStorage.setItem('ripple_ntp_project', project), [project]);
  useEffect(() => localStorage.setItem('ripple_ntp_model', modelId), [modelId]);
  useEffect(() => localStorage.setItem('ripple_ntp_effort', effort), [effort]);
  useEffect(() => {
    if (menu !== 'tab') return;
    const winChrome = (
      window as unknown as {
        chrome?: {
          tabs?: {
            query?: (
              q: { currentWindow: boolean },
              cb: (
                tabs: Array<{
                  id?: number;
                  title?: string;
                  url?: string;
                  active?: boolean;
                }>,
              ) => void,
            ) => void;
          };
        };
      }
    ).chrome;
    if (winChrome?.tabs?.query) {
      winChrome.tabs.query({ currentWindow: true }, (tabs) => {
        setOpenTabs(
          tabs
            .filter((t) => t.url)
            .map((t, idx) => {
              let domain = '';
              try {
                domain = new URL(t.url!).host;
              } catch {
                domain = t.url ?? '';
              }
              return {
                id: `tab-${t.id ?? idx}`,
                title: t.title || domain || 'Untitled tab',
                url: t.url!,
                domain,
              };
            }),
        );
      });
      return;
    }
    setOpenTabs([
      {
        id: 'tab-current',
        title: document.title || 'New Tab',
        url: window.location.href,
        domain: window.location.host || '127.0.0.1:4281',
      },
    ]);
  }, [menu]);
  useEffect(() => {
    if (menu === 'none') return;
    const onDown = (e: PointerEvent) => {
      if (!menuRef.current?.contains(e.target as Node)) setMenu('none');
    };
    const onKey = (e: KeyboardEvent) => e.key === 'Escape' && setMenu('none');
    document.addEventListener('pointerdown', onDown);
    document.addEventListener('keydown', onKey);
    return () => {
      document.removeEventListener('pointerdown', onDown);
      document.removeEventListener('keydown', onKey);
    };
  }, [menu]);

  function addProject() {
    const name = newProject.trim();
    if (!name) return;
    const next = projects.includes(name) ? projects : [...projects, name];
    setProjects(next);
    localStorage.setItem('ripple_custom_folders', JSON.stringify(next));
    setProject(name);
    setNewProject('');
    setMenu('none');
  }

  function addTab(t: OpenTab) {
    setChips((c) =>
      c.some((x) => x.kind === 'tab' && x.url === t.url)
        ? c
        : [...c, { kind: 'tab', label: t.title || t.domain, url: t.url }],
    );
    setMenu('none');
    inputRef.current?.focus();
  }

  const activeModel = useMemo(
    () => NTP_MODELS.find((m) => m.id === modelId) ?? NTP_MODELS[0],
    [modelId],
  );
  useEffect(
    () => localStorage.setItem('ripple_ntp_ask_first', askFirst ? '1' : '0'),
    [askFirst],
  );

  useEffect(() => {
    let alive = true;
    async function load() {
      try {
        const r = await fetch(`${RPC_URL}/threads`, { headers });
        if (alive) setOnline(r.ok);
        if (!r.ok) throw new Error();
        const { threads = [] } = (await r.json()) as { threads?: ThreadMetadata[] };
        const sorted = threads.sort((a, b) => b.updatedAt - a.updatedAt);
        if (alive) setHistory(sorted);
        const recent = sorted.slice(0, 3);
        const out = await Promise.all(
          recent.map(async (t) => {
            const er = await fetch(`${RPC_URL}/threads/${t.threadId}/events`, { headers });
            const { events = [] } = er.ok ? await er.json() : { events: [] };
            return summarise(t, events as AgentEvent[]);
          }),
        );
        if (alive) setCards(out);
      } catch {
        if (alive) setCards([]);
      }
    }
    load();
    const t = setInterval(load, 5000);
    return () => {
      alive = false;
      clearInterval(t);
    };
  }, [headers]);

  const suggestions = useMemo(
    () => buildSuggestions(text, autocomplete, chips.length > 0),
    [text, autocomplete, chips.length],
  );

  useEffect(() => {
    setSuggIndex(0);
    const q = text.trim();
    if (!q) {
      setAutocomplete([]);
      return;
    }
    const ctrl = new AbortController();
    const timer = setTimeout(() => {
      void fetchAutocompleteSuggestions(q, ctrl.signal).then((items) => {
        if (!ctrl.signal.aborted) {
          setAutocomplete(items);
        }
      });
    }, 110);
    return () => {
      clearTimeout(timer);
      ctrl.abort();
    };
  }, [text]);

  async function runSuggestion(item?: SuggestionItem, forceMode?: 'search' | 'chat') {
    const typed = (item?.label ?? text).trim();
    if (!typed || busy) return;
    saveRecentSearch(typed);

    const isChat =
      forceMode === 'chat' ||
      (forceMode !== 'search' && item?.kind === 'chat');

    if (!isChat) {
      window.location.href = toTargetUrl(typed);
      return;
    }

    const q = [
      ...chips.map((c) => (c.kind === 'file' ? `@file:${c.label}` : `@tab:${c.url ?? c.label}`)),
      typed,
    ].join(' ');
    setBusy(true);
    try {
      const res = await fetch(`${RPC_URL}/threads`, {
        method: 'POST',
        headers,
        body: JSON.stringify({
          title: q.slice(0, 48),
          repoPath: '.',
          provider: activeModel.provider,
          model: activeModel.model,
        }),
      });
      if (!res.ok) throw new Error();
      const { thread } = (await res.json()) as { thread: ThreadMetadata };
      if (project) {
        const map = readJson<Record<string, string>>('ripple_thread_folders', {});
        map[thread.threadId] = project;
        localStorage.setItem('ripple_thread_folders', JSON.stringify(map));
      }
      await fetch(`${RPC_URL}/threads/${thread.threadId}/turns`, {
        method: 'POST',
        headers,
        body: JSON.stringify({
          prompt: q,
          provider: activeModel.provider,
          model: activeModel.model,
          permissionMode: askFirst ? 'ask' : 'auto',
        }),
      });
      window.location.hash = `thread=${thread.threadId}`;
    } catch {
      sessionStorage.setItem('ripple_ntp_prompt', q);
      window.location.hash = 'agent';
    } finally {
      setBusy(false);
    }
  }

  const hasTasks = cards && cards.length > 0;

  return (
    <div class="ntp" onMouseDown={(e) => e.target === e.currentTarget && inputRef.current?.focus()}>
      {online === false && (
        <div class="ntp-connect">
          {connectOpen ? (
            <form
              class="ntp-connect-form"
              onSubmit={(e) => {
                e.preventDefault();
                if (!tokenDraft.trim()) return;
                localStorage.setItem('ripple_rpc_token', tokenDraft.trim());
                window.location.reload();
              }}
            >
              <input
                autoFocus
                type="password"
                placeholder="Orchestrator token"
                value={tokenDraft}
                onInput={(e) => setTokenDraft(e.currentTarget.value)}
              />
              <button type="submit">Connect</button>
            </form>
          ) : (
            <button class="ntp-connect-btn" onClick={() => setConnectOpen(true)}>
              <span class="ntp-connect-dot" /> Offline · chats aren’t saved
            </button>
          )}
        </div>
      )}
      <main class="ntp-main">
        <RippleMark />

        <form
          class={`ntp-box ${suggestions.length > 0 ? 'has-suggestions' : ''}`}
          onSubmit={(e) => {
            e.preventDefault();
            void runSuggestion(suggestions[suggIndex]);
          }}
        >
          <div class="ntp-box-top">
            {chips.length > 0 && (
              <div class="ntp-chips">
                {chips.map((c, i) => (
                  <span class="ntp-chip">
                    <AppIcon icon={c.kind === 'file' ? File01Icon : BrowserIcon} size={12} />
                    <span>{c.label}</span>
                    <button
                      type="button"
                      aria-label={`Remove ${c.label}`}
                      onClick={() => setChips(chips.filter((_, j) => j !== i))}
                    >
                      <AppIcon icon={Cancel01Icon} size={10} />
                    </button>
                  </span>
                ))}
              </div>
            )}
            <div class="ntp-input-row">
              <AppIcon icon={Search01Icon} size={16} className="ntp-input-icon" />
              <textarea
                ref={inputRef}
                autoFocus
                rows={1}
                value={text}
                placeholder="Search or ask anything..."
                onInput={(e) => setText(e.currentTarget.value)}
                onKeyDown={(e) => {
                  if (suggestions.length > 0 && e.key === 'ArrowDown') {
                    e.preventDefault();
                    setSuggIndex((i) => (i + 1) % suggestions.length);
                    return;
                  }
                  if (suggestions.length > 0 && e.key === 'ArrowUp') {
                    e.preventDefault();
                    setSuggIndex(
                      (i) => (i - 1 + suggestions.length) % suggestions.length,
                    );
                    return;
                  }
                  if (e.key === 'Enter' && (e.metaKey || e.ctrlKey) && e.shiftKey) {
                    e.preventDefault();
                    void runSuggestion(undefined, 'search');
                    return;
                  }
                  if (e.key === 'Enter' && e.metaKey && e.ctrlKey) {
                    e.preventDefault();
                    void runSuggestion(undefined, 'chat');
                    return;
                  }
                  if (e.key === 'Enter' && !e.shiftKey) {
                    e.preventDefault();
                    void runSuggestion(suggestions[suggIndex]);
                  }
                }}
              />
              {text.trim() && (
                <button
                  type="submit"
                  class="ntp-action-pill"
                  disabled={busy}
                >
                  <span>
                    {suggestions[suggIndex]?.kind === 'chat'
                      ? 'Chat'
                      : suggestions[suggIndex]?.kind === 'url'
                        ? 'Open'
                        : 'Google'}
                  </span>
                  <span class="ntp-return-glyph">↩</span>
                </button>
              )}
            </div>
          </div>

          {suggestions.length > 0 && (
            <div class="ntp-suggestions" role="listbox">
              {suggestions.map((item, idx) => (
                <button
                  key={item.id}
                  type="button"
                  role="option"
                  aria-selected={idx === suggIndex}
                  class={`ntp-sugg-row ${idx === suggIndex ? 'active' : ''}`}
                  onMouseEnter={() => setSuggIndex(idx)}
                  onClick={() => void runSuggestion(item)}
                >
                  <span class="ntp-sugg-left">
                    <AppIcon
                      icon={item.kind === 'chat' ? Message01Icon : Search01Icon}
                      size={14}
                      className="ntp-sugg-icon"
                    />
                    <span class="ntp-sugg-label">{item.label}</span>
                    {item.badge && (
                      <span class="ntp-sugg-badge">— {item.badge}</span>
                    )}
                  </span>
                  {item.shortcut && (
                    <span class="ntp-sugg-shortcut">{item.shortcut}</span>
                  )}
                </button>
              ))}
            </div>
          )}
        </form>

        <div class="ntp-under" ref={menuRef}>
          <div class="ntp-under-l">
            <input
              ref={fileRef}
              type="file"
              multiple
              hidden
              onChange={(e) => {
                const files = Array.from(e.currentTarget.files ?? []);
                setChips((c) => [...c, ...files.map((f) => ({ kind: 'file' as const, label: f.name }))]);
                e.currentTarget.value = '';
                inputRef.current?.focus();
              }}
            />
            <div class="ntp-pop-anchor">
              <button
                type="button"
                class={`ntp-ghost ${menu === 'add' || menu === 'tab' ? 'active' : ''}`}
                aria-label="Add context"
                onClick={() => setMenu(menu === 'add' ? 'none' : 'add')}
              >
                <AppIcon icon={Add01Icon} size={14} />
              </button>
              {menu === 'add' && (
                <div class="ntp-pop ntp-pop-sm">
                  <button
                    type="button"
                    onClick={() => {
                      setMenu('none');
                      fileRef.current?.click();
                    }}
                  >
                    <AppIcon icon={File01Icon} size={14} /> Upload a file
                  </button>
                  <button type="button" onClick={() => setMenu('tab')}>
                    <AppIcon icon={BrowserIcon} size={14} /> Add a tab
                  </button>
                </div>
              )}
              {menu === 'tab' && (
                <div class="ntp-pop ntp-pop-tabs">
                  {openTabs.length === 0 ? (
                    <div class="ntp-pop-empty">No open tabs</div>
                  ) : (
                    openTabs.map((t) => (
                      <button type="button" key={t.id} onClick={() => addTab(t)}>
                        <AppIcon icon={BrowserIcon} size={14} />
                        <span class="ntp-pop-trunc">{t.title}</span>
                      </button>
                    ))
                  )}
                </div>
              )}
            </div>
            <button
              type="button"
              class={`ntp-ghost ${askFirst ? '' : 'off'}`}
              title="Ripple stops and asks before it pays, books, sends or deletes anything"
              onClick={() => setAskFirst(!askFirst)}
            >
              <AppIcon icon={ShieldUserIcon} size={14} /> {askFirst ? 'Ask first' : 'Autopilot'}
            </button>
            <a
              href="ripple://settings/ai"
              target="_blank"
              rel="noopener noreferrer"
              class="ntp-ghost"
              title="Open Ripple AI settings"
            >
              AI settings
            </a>
          </div>
          <div class="ntp-pop-anchor">
            <button
              type="button"
              class={`ntp-ghost ntp-model ${menu === 'model' ? 'active' : ''}`}
              onClick={() => setMenu(menu === 'model' ? 'none' : 'model')}
            >
              {activeModel.label} · {effort}
              <AppIcon icon={ArrowDown01Icon} size={12} />
            </button>
            {menu === 'model' && (
              <div class="ntp-pop ntp-pop-right">
                {NTP_MODELS.map((m) => (
                  <button
                    type="button"
                    key={m.id}
                    class={activeModel.id === m.id ? 'on' : ''}
                    onClick={() => {
                      setModelId(m.id);
                      setMenu('none');
                    }}
                  >
                    <span class="ntp-pop-trunc">{m.label}</span>
                    {activeModel.id === m.id && <AppIcon icon={Tick02Icon} size={13} />}
                  </button>
                ))}
                <div class="ntp-pop-sep" />
                <div class="ntp-effort" role="group" aria-label="Reasoning effort">
                  {EFFORTS.map((lvl) => (
                    <button
                      type="button"
                      key={lvl}
                      class={effort === lvl ? 'on' : ''}
                      onClick={() => setEffort(lvl)}
                    >
                      {lvl}
                    </button>
                  ))}
                </div>
              </div>
            )}
          </div>
        </div>

        <section class="ntp-work">
          <div class="ntp-work-head">
            <div class="ntp-tabs">
              <button class={tab === 'tasks' ? 'on' : ''} onClick={() => setTab('tasks')}>
                Tasks
              </button>
              <button class={tab === 'history' ? 'on' : ''} onClick={() => setTab('history')}>
                History
              </button>
              <button class={tab === 'routines' ? 'on' : ''} onClick={() => setTab('routines')}>
                Routines
              </button>
            </div>
            {tab === 'tasks' && (
              <button class="ntp-all" onClick={() => setTab('history')}>
                All tasks <AppIcon icon={ArrowRight01Icon} size={12} />
              </button>
            )}
          </div>

          {tab === 'tasks' && hasTasks && (
            <div class="ntp-grid">
              {cards!.map((c) => (
                <a class="ntp-card" href={`#thread=${c.thread.threadId}`}>
                  <div class="ntp-card-meta">
                    {c.status === 'working' && (
                      <span class="ntp-live">
                        <AppIcon icon={Loading03Icon} size={12} className="ntp-spin" /> Working for{' '}
                        {duration(Date.now() - c.startedAt)}
                      </span>
                    )}
                    {c.status === 'needs-ok' && <span class="ntp-ok">Needs your OK</span>}
                    {c.status === 'done' && <span>{ago(c.thread.updatedAt)}</span>}
                    {c.status !== 'working' && <span class="ntp-dot" />}
                  </div>
                  <div class="ntp-card-title">{c.thread.title}</div>
                  {c.status === 'working' && c.steps.length > 0 ? (
                    <ul class="ntp-steps">
                      {c.steps.map((s) => (
                        <li>
                          <AppIcon icon={CheckmarkCircle02Icon} size={12} /> {s}
                        </li>
                      ))}
                    </ul>
                  ) : (
                    <p class="ntp-card-body">{c.summary || 'No reply yet.'}</p>
                  )}
                </a>
              ))}
            </div>
          )}

          {tab === 'tasks' && !hasTasks && (
            <div class="ntp-grid">
              {EXAMPLES.map((x) => (
                <button
                  class="ntp-card ntp-example"
                  onClick={() => {
                    setText(x.body);
                    inputRef.current?.focus();
                  }}
                >
                  <div class="ntp-card-meta">
                    <span>Try</span>
                  </div>
                  <div class="ntp-card-title">{x.title}</div>
                  <p class="ntp-card-body">{x.body}</p>
                </button>
              ))}
            </div>
          )}

          {tab === 'history' && (
            <div class="ntp-history">
              <label class="ntp-hsearch">
                <AppIcon icon={Search01Icon} size={14} />
                <input
                  placeholder="Search chats"
                  value={historyQuery}
                  onInput={(e) => setHistoryQuery(e.currentTarget.value)}
                />
              </label>
              {(() => {
                const folders = readJson<Record<string, string>>('ripple_thread_folders', {});
                const q = historyQuery.trim().toLowerCase();
                const rows = history.filter((t) => !q || t.title.toLowerCase().includes(q));
                if (rows.length === 0) {
                  return (
                    <div class="ntp-hempty">
                      {q ? 'No chats match.' : 'Your chats show up here.'}
                    </div>
                  );
                }
                let last = '';
                return rows.map((t) => {
                  const day = dayLabel(t.updatedAt);
                  const head = day !== last ? ((last = day), <div class="ntp-hday">{day}</div>) : null;
                  return (
                    <>
                      {head}
                      <a class="ntp-hrow" href={`#thread=${encodeURIComponent(t.threadId)}`}>
                        <AppIcon icon={Clock01Icon} size={13} />
                        <span class="ntp-htitle">{t.title}</span>
                        {folders[t.threadId] && <span class="ntp-htag">{folders[t.threadId]}</span>}
                        <span class="ntp-htime">
                          {new Date(t.updatedAt).toLocaleTimeString(undefined, {
                            hour: 'numeric',
                            minute: '2-digit',
                          })}
                        </span>
                      </a>
                    </>
                  );
                });
              })()}
            </div>
          )}

          {tab === 'routines' && (
            <div class="ntp-routines-wrap">
              <div class="ntp-empty">
                <AppIcon icon={RepeatIcon} size={16} />
                <div>
                  <div class="ntp-empty-title">No routines yet</div>
                  <div class="ntp-empty-body">
                    Ask Ripple to do something on a schedule, or start from an example below.
                  </div>
                </div>
              </div>
              <div class="ntp-grid">
                {ROUTINE_EXAMPLES.map((x) => (
                  <button
                    class="ntp-card ntp-example"
                    onClick={() => {
                      setText(x.body);
                      inputRef.current?.focus();
                    }}
                  >
                    <div class="ntp-card-meta">
                      <span>{x.schedule}</span>
                      {x.renderIcons()}
                    </div>
                    <div class="ntp-card-title">{x.title}</div>
                    <p class="ntp-card-body">{x.body}</p>
                  </button>
                ))}
              </div>
            </div>
          )}
        </section>
      </main>
    </div>
  );
}
