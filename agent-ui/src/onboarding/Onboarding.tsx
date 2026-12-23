import {
  Alert02Icon,
  ArrowLeft01Icon,
  Clock01Icon,
  CpuIcon,
  Key01Icon,
  Loading03Icon,
  Search01Icon,
  StarIcon,
  Tick02Icon,
  UserAccountIcon,
} from '@hugeicons/core-free-icons';
import { Waves } from '@phosphor-icons/react';
import type { ComponentChildren } from 'preact';
import { useCallback, useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { ProviderBrandIcon } from '../components/ui/BrandIcon';
import { AppIcon } from '../components/ui/Icon';
import { cn } from '../lib/utils';
import type { ProviderId } from '../types';
import {
  bridge,
  ImportItem,
  type AgentClis,
  type BrowserProfile,
  type SearchEngine,
  type TopSite,
} from './bridge';
import { BrowserLogo, EngineLogo, SiteLogo, siteLabel } from './brands';
import { EDGE_SHAPES, PALETTES, useEdgeMotion, useEdgeShape, useTheme, type ScreenPalette } from './palettes';
import { SCRIBBLE_AT, SCRIBBLE_WORD, WELCOME_LINES } from './taglines';
import { Water } from './water';
import './onboarding.css';

// Ripple's first-run popup: a welcome moment, four questions, a send-off.
//
//   1. Bring your stuff   which browser to import from (runs in the background)
//   2. Pin your apps      sidebar favorites, prefilled from imported history
//   3. Pick your agent    the default for the New Tab composer
//   4. Make Ripple home   default browser, Dock, search engine
//
// Every question has a sensible preselection, so Enter alone gets through.

type Step = 'welcome' | 'import' | 'apps' | 'agent' | 'home' | 'done';
const QUESTIONS: Step[] = ['import', 'apps', 'agent', 'home'];
const ORDER: Step[] = ['welcome', ...QUESTIONS, 'done'];

type ItemState = 'pending' | 'running' | 'done';
type ImportPhase = 'idle' | 'running' | 'done' | 'failed';

const IMPORT_ITEMS: Array<{ bit: number; label: string; icon: typeof Key01Icon; key: keyof BrowserProfile }> = [
  { bit: ImportItem.PASSWORDS, label: 'Passwords', icon: Key01Icon, key: 'passwords' },
  { bit: ImportItem.HISTORY, label: 'History', icon: Clock01Icon, key: 'history' },
  { bit: ImportItem.FAVORITES, label: 'Bookmarks', icon: StarIcon, key: 'favorites' },
  { bit: ImportItem.SEARCH_ENGINES, label: 'Search engines', icon: Search01Icon, key: 'search' },
  { bit: ImportItem.AUTOFILL_FORM_DATA, label: 'Autofill', icon: UserAccountIcon, key: 'autofillFormData' },
];

// The web apps the most people live in. Always shown as-is: we don't
// swap in history/top sites here.
const FALLBACK_SITES: TopSite[] = [
  { url: 'https://www.youtube.com/', title: 'YouTube' },
  { url: 'https://mail.google.com/', title: 'Gmail' },
  { url: 'https://web.whatsapp.com/', title: 'WhatsApp' },
  { url: 'https://chatgpt.com/', title: 'ChatGPT' },
  { url: 'https://app.slack.com/', title: 'Slack' },
  { url: 'https://calendar.google.com/', title: 'Google Calendar' },
];
const APP_COUNT = 6;

const SEARCH_CHOICES = [/^google/i, /bing/i, /perplexity/i];

/** Width of the left panel as a share of the window (matches .ob-split). */
const PANEL_SHARE = 0.48;

const FAREWELL = ['Good luck.', 'Have fun.', 'Enjoy!'];
const FAREWELL_START = 250; // ms after the done screen appears
const FAREWELL_STEP = 420; // between sentences
const DIVE_AT = 2500; // start diving through the words
const NATIVE_OUT_AFTER = 380; // then hand over to the native window animation

/** The panel colour (--ob-panel) as linear 0..1 RGB for the water shader. */
function panelRgb(): [number, number, number] {
  const v = getComputedStyle(document.documentElement).getPropertyValue('--ob-panel').trim();
  const m = /^#([0-9a-f]{6})$/i.exec(v);
  const n = m ? parseInt(m[1], 16) : 0x111318;
  return [(n >> 16) / 255, ((n >> 8) & 255) / 255, (n & 255) / 255];
}

/** Drop a stone into the water from anywhere (Stage listens). */
function dropAt(x: number, y: number, radius: number, strength: number) {
  window.dispatchEvent(new CustomEvent('ob-drop', { detail: { x, y, radius, strength } }));
}

// A picked tile takes on its app's colour.
const BRAND_TINT: Record<string, string> = {
  'mail.google.com': '#ea4335',
  'gmail.com': '#ea4335',
  'calendar.google.com': '#4285f4',
  'notion.so': '#ffffff',
  'app.slack.com': '#e01e5a',
  'slack.com': '#e01e5a',
  'github.com': '#ffffff',
  'linear.app': '#5e6ad2',
  'figma.com': '#a259ff',
  'youtube.com': '#ff0033',
  'web.whatsapp.com': '#25d366',
  'x.com': '#ffffff',
  'discord.com': '#5865f2',
  'trello.com': '#0c66e4',
  'chatgpt.com': '#10a37f',
  'claude.ai': '#d97757',
};
function tintFor(url: string): string {
  try {
    const host = new URL(url).hostname.replace(/^www\./, '');
    return BRAND_TINT[host] ?? '#ffffff';
  } catch {
    return '#ffffff';
  }
}

interface AgentOption {
  model: string; // NTP_MODELS id in ntp/NewTab.tsx
  provider?: ProviderId;
  name: string;
  blurb: string;
  cli?: keyof AgentClis;
  recommended?: boolean;
  soon?: boolean;
}

const AGENTS: AgentOption[] = [
  { model: 'sol-6-2', provider: 'codex', name: 'ChatGPT', blurb: 'Use your subscription', cli: 'codex', recommended: true },
  { model: 'opencode-default', provider: 'opencode', name: 'OpenCode', blurb: 'Use your subscription or any model', cli: 'opencode' },
];

const COMPACT_AGENTS: Array<{ model: string; name: string; icon: typeof Key01Icon }> = [
  { model: 'byok', name: 'Bring API key', icon: Key01Icon },
  { model: 'local-model', name: 'Install local model', icon: CpuIcon },
];

// Per-step hue for the stage gradient: the page "breathes" as you move on.
const STAGE_HUE: Record<Step, string> = {
  welcome: 'ob-hue-welcome',
  import: 'ob-hue-import',
  apps: 'ob-hue-apps',
  agent: 'ob-hue-agent',
  home: 'ob-hue-home',
  done: 'ob-hue-welcome',
};

export default function Onboarding() {
  const [step, setStep] = useState<Step>('welcome');
  const [dir, setDir] = useState<1 | -1>(1);

  // 1 · import
  const [browsers, setBrowsers] = useState<BrowserProfile[] | null>(null);
  const [appIcons, setAppIcons] = useState<Record<string, string>>({});
  const [selectedBrowsers, setSelectedBrowsers] = useState<Set<string>>(() => new Set());
  const [selectedProfiles, setSelectedProfiles] = useState<Record<string, number>>({});
  const [phase, setPhase] = useState<ImportPhase>('idle');
  const [items, setItems] = useState<Record<number, ItemState>>({});
  const [importingLabel, setImportingLabel] = useState<string>('');
  const importedFrom = useRef<string>('');
  const importQueueRef = useRef<BrowserProfile[]>([]);

  // 2 · apps
  const [sites, setSites] = useState<TopSite[]>(FALLBACK_SITES);
  const [pinned, setPinned] = useState<Set<string>>(
    () => new Set(FALLBACK_SITES.slice(0, 3).map((s) => s.url)),
  );
  const touchedApps = useRef(false);
  const pinCount = sites.filter((s) => pinned.has(s.url)).length;

  // 3 · agent
  const [clis, setClis] = useState<AgentClis | null>(null);
  const [agent, setAgent] = useState('sol-6-2');

  // 4 · home
  const [engines, setEngines] = useState<SearchEngine[]>([]);
  const [engine, setEngine] = useState<string>('');
  const [makeDefault, setMakeDefault] = useState(true);
  const [isDefault, setIsDefault] = useState(false);
  const [dock, setDock] = useState(true);

  // Load what each question needs up front, so no screen ever waits.
  useEffect(() => {
    Promise.all([bridge.getBrowsers(), bridge.getDefaultBrowserName().catch(() => '')])
      .then(([list, defaultName]) => {
        const norm = (s: string) =>
          s
            .toLowerCase()
            .replace(/\b(browser|mozilla)\b/g, '')
            .replace(/\s+/g, ' ')
            .trim();
        const target = norm(defaultName);
        const match = target
          ? list.find((b) => {
              const n = norm(b.name);
              return n === target || n.includes(target) || target.includes(n);
            })?.name
          : undefined;
        const ordered = match
          ? [...list.filter((b) => b.name === match), ...list.filter((b) => b.name !== match)]
          : list;
        setBrowsers(ordered);
        if (ordered.length) {
          const names = [...new Set(ordered.map((b) => b.name))];
          bridge.getAppIcons(names, 96).then(setAppIcons).catch(() => {});
          setSelectedBrowsers(new Set([ordered[0].name]));
          const defaults: Record<string, number> = {};
          for (const b of ordered) {
            if (!(b.name in defaults)) defaults[b.name] = b.index;
          }
          setSelectedProfiles(defaults);
        }
      })
      .catch(() => setBrowsers([]));
    bridge.getAgentClis().then(setClis).catch(() => setClis({ codex: false, opencode: false, antigravity: false }));
    bridge
      .getSearchEngines()
      .then((list) => {
        // Offer just these, in this order, when the browser has them.
        const top = SEARCH_CHOICES.map((re) => list.find((e) => re.test(e.name))).filter(
          (e): e is SearchEngine => !!e,
        );
        setEngines(top);
        setEngine((top.find((e) => /google/i.test(e.name)) ?? top[0])?.id ?? '');
      })
      .catch(() => {});
    bridge.isDefaultBrowser().then(setIsDefault).catch(() => {});
  }, []);

  const refreshSites = useCallback(() => {
    bridge
      .getTopSites()
      .then((list) => {
        void list;
        const merged = FALLBACK_SITES.slice(0, APP_COUNT);
        setSites(merged);
        if (!touchedApps.current) setPinned(new Set(merged.slice(0, 3).map((s) => s.url)));
      })
      .catch(() => {});
  }, []);

  const browserGroups = useMemo(() => {
    if (!browsers) return null;
    const map = new Map<string, BrowserProfile[]>();
    for (const b of browsers) {
      const list = map.get(b.name);
      if (list) list.push(b);
      else map.set(b.name, [b]);
    }
    return [...map.entries()].map(([name, profiles]) => ({ name, profiles }));
  }, [browsers]);

  const chosenProfiles = useMemo(() => {
    if (!browserGroups) return [];
    return browserGroups
      .filter((g) => selectedBrowsers.has(g.name))
      .map((g) => g.profiles.find((p) => p.index === selectedProfiles[g.name]) ?? g.profiles[0]);
  }, [browserGroups, selectedBrowsers, selectedProfiles]);

  const importable = useMemo(() => {
    if (!chosenProfiles.length) return [];
    return IMPORT_ITEMS.filter((i) => chosenProfiles.some((p) => p[i.key]));
  }, [chosenProfiles]);

  const beginNextImport = useCallback(() => {
    const next = importQueueRef.current.shift();
    if (!next) return false;
    const nextItems = IMPORT_ITEMS.filter((i) => next[i.key]);
    const bits = nextItems.reduce((acc, i) => acc | i.bit, 0);
    importedFrom.current = next.name;
    setImportingLabel(next.profileName ? `${next.name} (${next.profileName})` : next.name);
    setItems(Object.fromEntries(IMPORT_ITEMS.filter((i) => chosenProfiles.some((p) => p[i.key])).map((i) => [i.bit, 'pending' as ItemState])));
    setPhase('running');
    bridge.startImport(next, bits);
    return true;
  }, [chosenProfiles]);

  useEffect(() => {
    // Only react to an import this screen started: the browser broadcasts
    // status for any import (e.g. one from Settings, or a stale one).
    const offItem = bridge.onImport((e) => {
      if (!importedFrom.current) return;
      if (e.event === 'ImportItemStarted') setItems((m) => ({ ...m, [e.item]: 'running' }));
      if (e.event === 'ImportItemEnded') setItems((m) => ({ ...m, [e.item]: 'done' }));
    });
    const offStatus = bridge.onImportStatus((s) => {
      if (!importedFrom.current) return;
      if (s === 'inProgress') setPhase('running');
      if (s === 'succeeded') {
        if (beginNextImport()) return;
        setPhase('done');
        setItems((m) => Object.fromEntries(Object.keys(m).map((k) => [k, 'done' as ItemState])));
        refreshSites();
      }
      if (s === 'failed') {
        if (beginNextImport()) return;
        setPhase('failed');
      }
    });
    return () => {
      offItem();
      offStatus();
    };
  }, [refreshSites, beginNextImport]);

  const go = (next: Step) => {
    setDir(ORDER.indexOf(next) >= ORDER.indexOf(step) ? 1 : -1);
    setStep(next);
  };

  const startImport = () => {
    if (!chosenProfiles.length || phase === 'running' || phase === 'done') return;
    importQueueRef.current = [...chosenProfiles];
    beginNextImport();
  };

  const finish = async () => {
    if (engine) bridge.setSearchEngine(engine);
    if (makeDefault && !isDefault) bridge.setDefaultBrowser();
    if (dock) bridge.addToDock();
    // Ripple services (updates, filter lists, spellcheck) stay on, as their
    // default; this also records the choice so no services prompt appears later.
    await bridge.setServicesConsent(true).catch(() => {});
    go('done');
  };

  // The ending: "Good luck. Have fun. Enjoy!" lands one sentence at a time,
  // each with a drop in the water under it. Then we dive through the words
  // into the water while the native window grows into the browser and fades
  // (see ripple_onboarding_window.cc), so it feels like zooming into it.
  const [leaving, setLeaving] = useState(false);
  const farewellRef = useRef<HTMLHeadingElement>(null);
  useEffect(() => {
    if (step !== 'done') return;
    const timers: ReturnType<typeof setTimeout>[] = [];
    const words = farewellRef.current?.querySelectorAll<HTMLElement>('.ob-farewell-word') ?? [];
    words.forEach((el, i) => {
      timers.push(
        setTimeout(() => {
          const r = el.getBoundingClientRect();
          const box = el.closest('.ob-window')!.getBoundingClientRect();
          dropAt((r.left + r.width / 2 - box.left) / box.width, (r.top + r.height * 0.7 - box.top) / box.height, 0.02, -1.4);
        }, FAREWELL_START + i * FAREWELL_STEP + 120),
      );
    });
    timers.push(
      setTimeout(() => {
        setLeaving(true);
        dropAt(0.5, 0.5, 0.05, -3.2);
      }, DIVE_AT),
    );
    timers.push(setTimeout(() => bridge.finish({ pinned: sites.filter((s) => pinned.has(s.url)).map((s) => s.url), agent }), DIVE_AT + NATIVE_OUT_AFTER));
    return () => timers.forEach(clearTimeout);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [step]);

  const qIndex = QUESTIONS.indexOf(step);

  const primary: Record<Step, { label: string; action: () => void; disabled?: boolean }> = {
    welcome: { label: 'Get started', action: () => go('import') },
    import: {
      label:
        selectedBrowsers.size === 0
          ? 'Start fresh'
          : phase === 'idle'
            ? chosenProfiles.length === 1
              ? `Import from ${chosenProfiles[0].name}`
              : `Import from ${chosenProfiles.length} browsers`
            : 'Continue',
      action: () => {
        if (selectedBrowsers.size > 0 && phase === 'idle') startImport();
        else go('apps');
      },
      disabled: browsers === null,
    },
    apps: { label: pinCount ? 'Pin and continue' : 'Later', action: () => go('agent') },
    agent: { label: 'Continue', action: () => go('home') },
    home: { label: 'Get started', action: finish },
    done: { label: '', action: () => {} },
  };

  // Enter moves forward; Escape moves back on question screens (including back to welcome).
  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      if (e.isComposing) return;
      if (e.key === 'Escape' && qIndex >= 0) {
        e.preventDefault();
        go(ORDER[ORDER.indexOf(step) - 1]);
        return;
      }
      if (e.key !== 'Enter') return;
      const p = primary[step];
      if (p.disabled || step === 'done') return;
      e.preventDefault();
      p.action();
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  });

  const theme = useTheme();
  const palette = PALETTES[theme][step];

  return (
    <div
      class={cn(
        'ob-window',
        STAGE_HUE[step],
        `theme-${theme}`,
        palette.ink === 'dark' && 'is-ink-dark',
        leaving && 'is-leaving',
      )}
    >
      <Stage step={step} palette={palette} />

      {step === 'welcome' && (
        <section key="welcome" class="ob-full ob-enter">
          <div class="ob-brand">
            <span class="ob-mark">
              <Waves size={18} weight="bold" />
            </span>
            <span class="ob-brand-name">Ripple</span>
          </div>
          <h1 class="ob-display">
            {WELCOME_LINES.map((line, i) => (
              <InsertLine key={i} text={line} before={SCRIBBLE_AT.line === i ? SCRIBBLE_AT.before : undefined} />
            ))}
          </h1>
          <PrimaryButton onClick={primary.welcome.action} label={primary.welcome.label} />
        </section>
      )}

      {step === 'done' && (
        <section key="done" class="ob-full ob-done">
          <h1 class="ob-farewell" ref={farewellRef}>
            {FAREWELL.map((t, i) => (
              <span key={t} class="ob-farewell-word" style={{ animationDelay: `${FAREWELL_START + i * FAREWELL_STEP}ms` }}>
                {t}
              </span>
            ))}
          </h1>
          {!bridge.native && (
            <button class="ob-link ob-replay" onClick={() => location.reload()}>
              Replay (dev preview)
            </button>
          )}
        </section>
      )}

      {qIndex >= 0 && (
        <div class="ob-split">
          <Progress index={qIndex} />
          <aside class="ob-left">
            <header class="ob-left-head">
              {qIndex > 0 ? (
                <button class="ob-back" onClick={() => go(QUESTIONS[qIndex - 1])}>
                  <AppIcon icon={ArrowLeft01Icon} size={14} />
                  Back
                </button>
              ) : (
                <span />
              )}
            </header>

            <div key={step} class={cn('ob-copy ob-enter', dir < 0 && 'ob-enter-back')}>
              <h2 class="ob-title">
                {COPY[step as keyof typeof COPY].title[0]}
                <br />
                {COPY[step as keyof typeof COPY].title[1]}
              </h2>
              <p class="ob-body">{COPY[step as keyof typeof COPY].body}</p>
            </div>

            <footer class="ob-left-foot">
              <div class={cn(((step === 'apps' && pinCount > 0) || step === 'agent') && 'ob-foot-row')}>
                <PrimaryButton
                  onClick={primary[step].action}
                  label={primary[step].label}
                  disabled={primary[step].disabled}
                  wide
                />
                {step === 'apps' && pinCount > 0 && (
                  <button
                    class="ob-skip"
                    onClick={() => {
                      touchedApps.current = true;
                      setPinned(new Set());
                      go('agent');
                    }}
                  >
                    Later
                  </button>
                )}
                {step === 'agent' && (
                  <button
                    class="ob-skip"
                    onClick={() => {
                      setAgent('sol-6-2');
                      go('home');
                    }}
                  >
                    Later
                  </button>
                )}
              </div>
            </footer>
          </aside>

          <main key={`r-${step}`} class={cn('ob-right ob-enter ob-enter-late', dir < 0 && 'ob-enter-back')}>
            {step === 'import' &&
              (phase === 'idle' ? (
                <BrowserChoices
                  groups={browserGroups}
                  icons={appIcons}
                  selectedBrowsers={selectedBrowsers}
                  selectedProfiles={selectedProfiles}
                  onToggleBrowser={(name) =>
                    setSelectedBrowsers((prev) => {
                      const next = new Set(prev);
                      if (next.has(name)) next.delete(name);
                      else next.add(name);
                      return next;
                    })
                  }
                  onSelectProfile={(name, index) => {
                    setSelectedProfiles((prev) => ({ ...prev, [name]: index }));
                    setSelectedBrowsers((prev) => {
                      if (prev.has(name)) return prev;
                      const next = new Set(prev);
                      next.add(name);
                      return next;
                    });
                  }}
                  onStartFresh={() => setSelectedBrowsers(new Set())}
                />
              ) : (
                <ImportProgress
                  name={chosenProfiles.length > 1 ? `${chosenProfiles.length} browsers` : importingLabel || importedFrom.current}
                  browserNames={chosenProfiles.map((p) => p.name)}
                  icons={appIcons}
                  phase={phase}
                  items={importable}
                  state={items}
                />
              ))}

            {step === 'apps' && (
              <AppGrid
                sites={sites}
                pinned={pinned}
                onToggle={(url) => {
                  touchedApps.current = true;
                  setPinned((s) => {
                    const n = new Set(s);
                    if (n.has(url)) n.delete(url);
                    else n.add(url);
                    return n;
                  });
                }}
              />
            )}

            {step === 'agent' && <AgentChoices clis={clis} value={agent} onChange={setAgent} />}

            {step === 'home' && (
              <div class="ob-stack">
                <ToggleRow
                  title="Make Ripple your default browser"
                  hint={isDefault ? 'Already your default' : undefined}
                  on={makeDefault || isDefault}
                  disabled={isDefault}
                  onChange={setMakeDefault}
                />
                <ToggleRow title="Keep Ripple in the Dock" on={dock} onChange={setDock} />
                {engines.length > 0 && (
                  <div class="ob-row ob-row-col">
                    <div>
                      <p class="ob-row-title">Default search engine</p>
                      <p class="ob-row-hint">For anything that isn’t a task for your agent</p>
                    </div>
                    <div class="ob-segment" role="radiogroup">
                      {engines.map((e) => (
                        <button
                          key={e.id}
                          role="radio"
                          aria-checked={engine === e.id}
                          class={cn('ob-seg', engine === e.id && 'is-on')}
                          onClick={() => setEngine(e.id)}
                        >
                          <EngineLogo name={e.name} iconURL={e.iconURL} size={15} />
                          <span>{e.name.replace(/^Microsoft\s+/i, '')}</span>
                        </button>
                      ))}
                    </div>
                  </div>
                )}
              </div>
            )}
          </main>
        </div>
      )}
    </div>
  );
}

const COPY = {
  import: {
    title: ['Bring your', 'stuff along.'],
    body: 'Import passwords, history and bookmarks from any of these browsers.',
  },
  apps: {
    title: ['Pin the apps', 'you live in.'],
    body: 'You can change these anytime later.',
  },
  agent: {
    title: ['Pick your', 'agent.'],
    body: 'You’ll sign in once setup finishes.',
  },
  home: {
    title: ['Make Ripple', 'home.'],
    body: 'A few last switches.',
  },
} as const;

// ---------------------------------------------------------------------------

function dedupe(list: TopSite[]): TopSite[] {
  const seen = new Set<string>();
  return list.filter((s) => {
    let key = s.url;
    try {
      key = new URL(s.url).hostname.replace(/^www\./, '');
    } catch {
      /* keep url */
    }
    if (seen.has(key)) return false;
    seen.add(key);
    return true;
  });
}


function Stage({ step, palette }: { step: Step; palette: ScreenPalette }) {
  const full = step === 'welcome' || step === 'done';
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const water = useRef<Water | null>(null);
  const [webgl, setWebgl] = useState(true);

  useEffect(() => {
    const canvas = canvasRef.current!;
    const w = Water.create(canvas, palette);
    if (!w) {
      setWebgl(false);
      return;
    }
    water.current = w;
    w.run();
    if (import.meta.env.DEV) (window as unknown as { __water?: Water }).__water = w;

    // One drop as the window opens; after that the water only moves where
    // the cursor touches it.
    const opening = setTimeout(() => w.drop(0.5, 0.42, 0.03, -1.6), 450);

    const onMove = (() => {
      let last = { x: -1, y: -1, t: 0 };
      return (e: PointerEvent) => {
        const now = performance.now();
        if (now - last.t < 16 || Math.hypot(e.clientX - last.x, e.clientY - last.y) < 3) return;
        last = { x: e.clientX, y: e.clientY, t: now };
        const r = canvas.getBoundingClientRect();
        w.drop((e.clientX - r.left) / r.width, (e.clientY - r.top) / r.height, 0.012, -0.22);
      };
    })();
    window.addEventListener('pointermove', onMove, { passive: true });

    const onDrop = (e: Event) => {
      const d = (e as CustomEvent<{ x: number; y: number; radius: number; strength: number }>).detail;
      w.drop(d.x, d.y, d.radius, d.strength);
    };
    window.addEventListener('ob-drop', onDrop);

    return () => {
      clearTimeout(opening);
      window.removeEventListener('pointermove', onMove);
      window.removeEventListener('ob-drop', onDrop);
      w.destroy();
      water.current = null;
    };
  }, []);

  // The left panel is frosted glass drawn by the water itself, so its edge
  // bends with the waves. It slides in when the questions start and back out
  // for the last screen. (Without WebGL, the CSS panel in .ob-left is used.)
  const split = !full;
  const motion = useEdgeMotion();
  useEffect(() => {
    water.current?.setPanel(split ? PANEL_SHARE : 0, panelRgb(), split ? 340 : 260, true);
  }, [split]);
  useEffect(() => water.current?.setPanelWave(motion === 'ripple'), [motion]);
  const shape = useEdgeShape();
  useEffect(() => water.current?.setPanelShape(EDGE_SHAPES.indexOf(shape)), [shape]);

  // Each step (and each theme) only shifts the colour of the surface.
  useEffect(() => {
    water.current?.setPalette(palette);
  }, [palette]);

  return (
    <div class={cn('ob-stage', full && 'is-full', !webgl && 'is-fallback')} aria-hidden>
      <canvas ref={canvasRef} class="ob-water" />
      {!webgl && (
        <>
          <div class="ob-blob ob-blob-a" />
          <div class="ob-blob ob-blob-b" />
          <div class="ob-blob ob-blob-c" />
        </>
      )}
    </div>
  );
}

/** One headline line, optionally with the handwritten word inserted before
 *  `before`, proofreader-style: the word sits above the line and a small
 *  hand-drawn caret in the gap points up at it. */
function InsertLine({ text, before }: { text: string; before?: string }) {
  const at = before ? text.search(new RegExp(`\\b${before}\\b`)) : -1;
  if (at < 0) return <span class="ob-line">{text}</span>;
  return (
    <span class="ob-line has-ins">
      {text.slice(0, at)}
      <span class="ob-ins" aria-hidden>
        <svg class="ob-ins-caret" viewBox="0 0 30 26" fill="none">
          <path d="M3 23 C 7 16, 11 9, 14.5 3 C 17.5 9, 21 15.5, 27 22" />
        </svg>
        <span class="ob-ins-word">{SCRIBBLE_WORD}</span>
      </span>
      <span class="ob-sr">{SCRIBBLE_WORD} </span>
      {text.slice(at)}
    </span>
  );
}

function Progress({ index }: { index: number }) {
  return (
    <div class="ob-progress" aria-label={`Step ${index + 1} of ${QUESTIONS.length}`}>
      {QUESTIONS.map((_, i) => (
        <span key={i} class={cn(i < index && 'is-past', i === index && 'is-now')} />
      ))}
    </div>
  );
}

function PrimaryButton({ label, onClick, disabled, wide }: { label: string; onClick: () => void; disabled?: boolean; wide?: boolean }) {
  return (
    <button class={cn('ob-primary', wide && 'is-wide')} onClick={onClick} disabled={disabled}>
      <span>{label}</span>
      <kbd>⏎</kbd>
    </button>
  );
}

function Choice({
  selected,
  onSelect,
  children,
  delay = 0,
  disabled,
}: {
  selected: boolean;
  onSelect: () => void;
  children: ComponentChildren;
  delay?: number;
  disabled?: boolean;
}) {
  return (
    <button
      role="radio"
      aria-checked={selected}
      disabled={disabled}
      class={cn('ob-choice ob-pop', selected && 'is-on', disabled && 'is-soon')}
      style={{ animationDelay: `${delay}ms` }}
      onClick={onSelect}
    >
      <span class="ob-radio" />
      {children}
    </button>
  );
}

function BrowserChoices({
  groups,
  icons,
  selectedBrowsers,
  selectedProfiles,
  onToggleBrowser,
  onSelectProfile,
  onStartFresh,
}: {
  groups: Array<{ name: string; profiles: BrowserProfile[] }> | null;
  icons: Record<string, string>;
  selectedBrowsers: Set<string>;
  selectedProfiles: Record<string, number>;
  onToggleBrowser: (name: string) => void;
  onSelectProfile: (name: string, index: number) => void;
  onStartFresh: () => void;
}) {
  const [atEnd, setAtEnd] = useState(false);

  if (groups === null) {
    return (
      <div class="ob-center ob-muted">
        <AppIcon icon={Loading03Icon} size={18} className="ob-spin" />
        Looking for your browsers…
      </div>
    );
  }
  return (
    <div class="ob-stack" role="group" aria-label="Browsers to import">
      <div
        class={cn('ob-scroll', groups.length > 3 && 'is-scrolling', atEnd && 'is-end')}
        onScroll={(e) => {
          const el = e.currentTarget;
          setAtEnd(el.scrollTop + el.clientHeight >= el.scrollHeight - 2);
        }}
      >
        {groups.map((g, i) => {
          const checked = selectedBrowsers.has(g.name);
          const activeIndex = selectedProfiles[g.name] ?? g.profiles[0].index;
          const activeProfile = g.profiles.find((p) => p.index === activeIndex) ?? g.profiles[0];
          return (
            <button
              key={g.name}
              type="button"
              role="checkbox"
              aria-checked={checked}
              class={cn('ob-choice ob-pop', checked && 'is-on')}
              style={{ animationDelay: `${Math.min(i, 3) * 45}ms` }}
              onClick={() => onToggleBrowser(g.name)}
            >
              <span class={cn('ob-check', checked && 'is-on')}>
                <AppIcon icon={Tick02Icon} size={12} strokeWidth={2.8} />
              </span>
              <span class="ob-choice-text">
                <span class="ob-choice-title">{g.name}</span>
                {g.profiles.length > 1 ? (
                  <select
                    class="ob-profile-select"
                    aria-label={`${g.name} profile`}
                    value={activeIndex}
                    onClick={(e) => e.stopPropagation()}
                    onChange={(e) => {
                      e.stopPropagation();
                      onSelectProfile(g.name, Number(e.currentTarget.value));
                    }}
                  >
                    {g.profiles.map((p) => (
                      <option key={p.index} value={p.index}>
                        {p.profileName || 'Default'}
                      </option>
                    ))}
                  </select>
                ) : (
                  activeProfile.profileName && <span class="ob-choice-hint">{activeProfile.profileName}</span>
                )}
              </span>
              {icons[g.name] ? (
                <img class="ob-browser-icon" src={icons[g.name]} width={30} height={30} alt="" />
              ) : (
                <span class="ob-browser-icon">
                  <BrowserLogo name={g.name} size={28} />
                </span>
              )}
            </button>
          );
        })}
      </div>
      <Choice selected={selectedBrowsers.size === 0} onSelect={onStartFresh} delay={Math.min(groups.length, 4) * 45}>
        <span class="ob-choice-text">
          <span class="ob-choice-title">Start fresh</span>
          <span class="ob-choice-hint">Nothing to bring over</span>
        </span>
      </Choice>
    </div>
  );
}

function ImportProgress({
  name,
  browserNames,
  icons,
  phase,
  items,
  state,
}: {
  name: string;
  browserNames: string[];
  icons: Record<string, string>;
  phase: ImportPhase;
  items: typeof IMPORT_ITEMS;
  state: Record<number, ItemState>;
}) {
  const visibleItems = items.filter((i) => i.bit !== ImportItem.SEARCH_ENGINES);
  const done = visibleItems.filter((i) => state[i.bit] === 'done').length;
  const pct = phase === 'done' ? 100 : Math.max(6, Math.round((done / Math.max(visibleItems.length, 1)) * 100));
  const uniqueNames = [...new Set(browserNames)];
  return (
    <div class="ob-import">
      <div class="ob-import-head">
        <div class="ob-import-icons">
          {(uniqueNames.length ? uniqueNames : [name]).map((bName) =>
            icons[bName] ? (
              <img key={bName} class="ob-import-app" src={icons[bName]} width={32} height={32} alt="" />
            ) : (
              <span key={bName} class="ob-import-logo">
                <BrowserLogo name={bName} size={28} />
              </span>
            ),
          )}
        </div>
        <div>
          <p class="ob-choice-title">
            {phase === 'done' ? `Imported from ${name}` : phase === 'failed' ? `Couldn’t finish importing from ${name}` : `Importing from ${name}`}
          </p>
          <p class="ob-choice-hint">
            {phase === 'done'
              ? 'All set. Continue whenever you’re ready.'
              : phase === 'failed'
                ? 'You can retry from Settings → Import.'
                : 'Keep going, this finishes on its own.'}
          </p>
        </div>
      </div>
      <div class="ob-chips">
        {visibleItems.map((i, n) => {
          const s = state[i.bit] ?? 'pending';
          return (
            <div key={i.bit} class={cn('ob-chip ob-pop', `is-${s}`)} style={{ animationDelay: `${n * 50}ms` }}>
              <AppIcon icon={i.icon} size={16} />
              <span>{i.label}</span>
              <span class="ob-chip-state">
                {s === 'done' ? (
                  <AppIcon icon={Tick02Icon} size={12} strokeWidth={2.5} />
                ) : s === 'running' ? (
                  <AppIcon icon={Loading03Icon} size={13} className="ob-spin" />
                ) : null}
              </span>
            </div>
          );
        })}
      </div>
      <div class="ob-bar">
        <span style={{ width: `${pct}%` }} />
      </div>
    </div>
  );
}

/** Zen-style: a little browser window whose sidebar holds the app grid. */
function AppGrid({ sites, pinned, onToggle }: { sites: TopSite[]; pinned: Set<string>; onToggle: (url: string) => void }) {
  return (
    <div class="ob-mock">
      <div class="ob-mock-dots" aria-hidden>
        <i />
        <i />
        <i />
      </div>
      <div class="ob-grid">
        {sites.map((s, i) => {
          return <AppTile key={s.url} site={s} on={pinned.has(s.url)} delay={i * 35} onToggle={() => onToggle(s.url)} />;
        })}
      </div>
      <div class="ob-mock-line" aria-hidden />
      <div class="ob-mock-line" aria-hidden />
    </div>
  );
}

// Reads the colour the logo actually renders with (its average saturated,
// opaque pixel) so the tile tint matches what's on screen.
function sampleTint(tile: HTMLElement): Promise<string | null> {
  const el = tile.querySelector('img, svg');
  if (!el) return Promise.resolve(null);
  let src: string;
  if (el instanceof HTMLImageElement) src = el.currentSrc || el.src;
  else {
    const svg = el.cloneNode(true) as SVGElement;
    svg.setAttribute('xmlns', 'http://www.w3.org/2000/svg');
    src = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svg.outerHTML);
  }
  return new Promise((done) => {
    const img = new Image();
    img.crossOrigin = 'anonymous';
    img.onerror = () => done(null);
    img.onload = () => {
      try {
        const n = 32;
        const c = document.createElement('canvas');
        c.width = c.height = n;
        const g = c.getContext('2d', { willReadFrequently: true })!;
        g.drawImage(img, 0, 0, n, n);
        const d = g.getImageData(0, 0, n, n).data;
        let r = 0, gr = 0, b = 0, w = 0, lr = 0, lg = 0, lb = 0, lw = 0;
        for (let i = 0; i < d.length; i += 4) {
          if (d[i + 3] < 128) continue;
          const mx = Math.max(d[i], d[i + 1], d[i + 2]);
          const mn = Math.min(d[i], d[i + 1], d[i + 2]);
          const sat = mx ? (mx - mn) / mx : 0;
          lr += d[i]; lg += d[i + 1]; lb += d[i + 2]; lw++;
          if (sat < 0.35 || mx < 60) continue;
          r += d[i] * sat; gr += d[i + 1] * sat; b += d[i + 2] * sat; w += sat;
        }
        // Mostly grey logos (ChatGPT, Notion): use their plain average.
        if (w < lw * 0.15) { if (!lw) return done(null); r = lr; gr = lg; b = lb; w = lw; }
        const hex = (v: number) => Math.round(v / w).toString(16).padStart(2, '0');
        done(`#${hex(r)}${hex(gr)}${hex(b)}`);
      } catch {
        done(null);
      }
    };
    img.src = src;
  });
}

function AppTile({ site, on, delay, onToggle }: { site: TopSite; on: boolean; delay: number; onToggle: () => void }) {
  const ref = useRef<HTMLButtonElement>(null);
  const [tint, setTint] = useState(() => tintFor(site.url));
  useEffect(() => {
    let live = true;
    const t = setTimeout(() => {
      if (ref.current) void sampleTint(ref.current).then((c) => live && c && setTint(c));
    }, 400);
    return () => {
      live = false;
      clearTimeout(t);
    };
  }, [site.url]);
  return (
    <button
      ref={ref}
      class={cn('ob-tile ob-pop', on && 'is-on')}
      style={{ animationDelay: `${delay}ms`, '--tint': tint }}
      aria-pressed={on}
      aria-label={siteLabel(site)}
      title={siteLabel(site)}
      onClick={onToggle}
    >
      <SiteLogo url={site.url} title={site.title} size={30} native={bridge.native} />
    </button>
  );
}

function AgentChoices({ value, onChange }: { clis: AgentClis | null; value: string; onChange: (v: string) => void }) {
  return (
    <div class="ob-stack" role="radiogroup">
      {AGENTS.map((a, i) => (
        <Choice key={a.model} selected={value === a.model} onSelect={() => onChange(a.model)} delay={i * 45} disabled={a.soon}>
          <span class="ob-choice-logo is-left">
            {a.provider ? <ProviderBrandIcon provider={a.provider} size={22} /> : <AppIcon icon={Key01Icon} size={20} />}
          </span>
          <span class="ob-choice-text">
            <span class="ob-choice-title">
              {a.name}
              {a.recommended && <span class="ob-tag">Recommended</span>}
            </span>
            <span class="ob-choice-hint">{a.blurb}</span>
          </span>
          {a.soon && <span class="ob-status is-wait">Coming soon</span>}
        </Choice>
      ))}
      <div class="ob-agent-row">
        {COMPACT_AGENTS.map((c, i) => {
          const selected = value === c.model;
          const isLocal = c.model === 'local-model';
          const btn = (
            <button
              key={c.model}
              type="button"
              role="radio"
              aria-checked={selected}
              class={cn('ob-choice ob-choice-compact ob-pop', selected && 'is-on')}
              style={{ animationDelay: `${(AGENTS.length + i) * 45}ms` }}
              onClick={() => onChange(c.model)}
            >
              <span class="ob-choice-logo is-left is-compact">
                <AppIcon icon={c.icon} size={16} />
              </span>
              <span class="ob-choice-title">{c.name}</span>
            </button>
          );
          if (!isLocal) return btn;
          return (
            <div key={c.model} class="ob-local-wrap">
              {btn}
              <div class="ob-warn-popover" role="tooltip">
                <span>
                  <AppIcon icon={Alert02Icon} size={14} className="ob-warn-icon" />
                  <strong>High-spec devices only.</strong> Local models use heavy RAM and compute and will slow down your system unless you have plenty of memory. Avoid this unless needed — <strong>ChatGPT</strong> is free and works with your existing subscription.
                </span>
              </div>
            </div>
          );
        })}
      </div>
    </div>
  );
}

function ToggleRow({
  title,
  hint,
  on,
  onChange,
  disabled,
}: {
  title: string;
  hint?: string;
  on: boolean;
  onChange: (v: boolean) => void;
  disabled?: boolean;
}) {
  return (
    <button
      class={cn('ob-row ob-pop', disabled && 'is-disabled')}
      role="switch"
      aria-checked={on}
      disabled={disabled}
      onClick={() => onChange(!on)}
    >
      <span class={cn('ob-check', on && 'is-on')}>
        <AppIcon icon={Tick02Icon} size={12} strokeWidth={2.8} />
      </span>
      <span class="ob-choice-text">
        <span class="ob-row-title">{title}</span>
        {hint && <span class="ob-row-hint">{hint}</span>}
      </span>
    </button>
  );
}
