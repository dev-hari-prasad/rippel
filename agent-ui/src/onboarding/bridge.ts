// Talks to the native side of chrome://setup.
//
// Inside the browser the page is a WebUI, so `chrome.send` reaches the
// message handlers registered in onboarding_page_ui.cc. Promise replies come
// back through `cr.webUIResponse` and events through
// `cr.webUIListenerCallback`; this file installs a minimal `cr` shim for both
// so the page does not need chrome://resources.
//
// Outside the browser (`npm run dev`, then /onboarding.html) a mock with fake
// browsers and a timed import stands in, so the screens can be built and
// reviewed without a Chromium build.

export interface BrowserProfile {
  index: number;
  name: string;
  profileName: string;
  history: boolean;
  favorites: boolean;
  passwords: boolean;
  search: boolean;
  autofillFormData: boolean;
}

export interface SearchEngine {
  id: string;
  name: string;
  iconURL?: string;
  default: boolean;
}

export interface TopSite {
  url: string;
  title: string;
}

export interface AgentClis {
  codex: boolean;
  opencode: boolean;
  antigravity: boolean;
}

export interface FinishPayload {
  /** URLs to pin as sidebar favorites. */
  pinned: string[];
  /** NTP model id the composer starts on (see NTP_MODELS in NewTab.tsx). */
  agent: string;
}

/** Bits from user_data_importer::ImportItem. */
export const ImportItem = {
  HISTORY: 1 << 0,
  FAVORITES: 1 << 1,
  PASSWORDS: 1 << 3,
  SEARCH_ENGINES: 1 << 4,
  AUTOFILL_FORM_DATA: 1 << 6,
} as const;

export type ImportEvent =
  | { event: 'ImportStarted' }
  | { event: 'ImportItemStarted'; item: number }
  | { event: 'ImportItemEnded'; item: number }
  | { event: 'ImportEnded' };

type Listener = (...args: unknown[]) => void;

export interface Bridge {
  readonly native: boolean;
  getBrowsers(): Promise<BrowserProfile[]>;
  getDefaultBrowserName(): Promise<string>;
  startImport(profile: BrowserProfile, items: number): void;
  onImport(cb: (e: ImportEvent) => void): () => void;
  onImportStatus(cb: (status: 'inProgress' | 'succeeded' | 'failed') => void): () => void;
  getTopSites(): Promise<TopSite[]>;
  getAgentClis(): Promise<AgentClis>;
  /** macOS's own icon for each app name (data: URLs); names not found are left out. */
  getAppIcons(names: string[], px: number): Promise<Record<string, string>>;
  getSearchEngines(): Promise<SearchEngine[]>;
  setSearchEngine(id: string): void;
  isDefaultBrowser(): Promise<boolean>;
  setDefaultBrowser(): void;
  setLaunchAtLogin(enabled: boolean): void;
  addToDock(): void;
  setServicesConsent(enabled: boolean): Promise<void>;
  finish(payload: FinishPayload): void;
}

// ---------------------------------------------------------------------------
// Native (chrome://setup)

declare global {
  interface Window {
    chrome?: { send?: (msg: string, args?: unknown[]) => void };
    cr?: {
      webUIResponse: (id: string, ok: boolean, value: unknown) => void;
      webUIListenerCallback: (event: string, ...args: unknown[]) => void;
    };
  }
}

function createNativeBridge(send: (msg: string, args?: unknown[]) => void): Bridge {
  let nextId = 0;
  const pending = new Map<string, { resolve: (v: unknown) => void; reject: (e: unknown) => void }>();
  const listeners = new Map<string, Set<Listener>>();

  window.cr = {
    webUIResponse(id, ok, value) {
      const p = pending.get(id);
      if (!p) return;
      pending.delete(id);
      if (ok) p.resolve(value);
      else p.reject(value);
    },
    webUIListenerCallback(event, ...args) {
      listeners.get(event)?.forEach((fn) => fn(...args));
    },
  };

  const call = <T,>(msg: string, ...args: unknown[]): Promise<T> =>
    new Promise<T>((resolve, reject) => {
      const id = `ripple_${msg}_${nextId++}`;
      pending.set(id, { resolve: resolve as (v: unknown) => void, reject });
      send(msg, [id, ...args]);
    });

  const listen = (event: string, fn: Listener) => {
    if (!listeners.has(event)) listeners.set(event, new Set());
    listeners.get(event)!.add(fn);
    return () => listeners.get(event)?.delete(fn);
  };

  return {
    native: true,
    getBrowsers: () => call<BrowserProfile[]>('initializeImportDialog'),
    getDefaultBrowserName: () => call<string>('getDefaultBrowserName'),
    startImport(profile, items) {
      // Keys are prefs::kImportDialog* in chrome/common/pref_names.h.
      send('importData', [
        profile.index,
        {
          import_dialog_history: !!(items & ImportItem.HISTORY),
          import_dialog_bookmarks: !!(items & ImportItem.FAVORITES),
          import_dialog_saved_passwords: !!(items & ImportItem.PASSWORDS),
          import_dialog_search_engine: !!(items & ImportItem.SEARCH_ENGINES),
          import_dialog_autofill_form_data: !!(items & ImportItem.AUTOFILL_FORM_DATA),
          import_dialog_extensions: false,
        },
      ]);
    },
    onImport: (cb) => listen('import-item-progress', (e) => cb(e as ImportEvent)),
    onImportStatus: (cb) =>
      listen('import-data-status-changed', (s) => cb(s as 'inProgress' | 'succeeded' | 'failed')),
    getTopSites: () => call<TopSite[]>('getTopSites'),
    getAgentClis: () => call<AgentClis>('getAgentClis'),
    getAppIcons: (names, px) => call<Record<string, string>>('getAppIcons', names, px),
    async getSearchEngines() {
      const info = await call<{
        defaults?: SearchEngine[];
        actives?: SearchEngine[];
        others?: SearchEngine[];
      }>('getSearchEnginesList');
      return [...(info.defaults ?? []), ...(info.actives ?? []), ...(info.others ?? [])];
    },
    // ChoiceMadeLocation::kOther = 0; no guest choice to save.
    setSearchEngine: (id) => send('setDefaultSearchEngine', [id, 0, null]),
    async isDefaultBrowser() {
      const s = await call<{ isDefault: boolean }>('requestDefaultBrowserState');
      return s.isDefault;
    },
    setDefaultBrowser: () => send('setAsDefaultBrowser'),
    setLaunchAtLogin: (enabled) => send('setLaunchAtLogin', [enabled]),
    addToDock: () => send('addToDock'),
    async setServicesConsent(enabled) {
      // Pref names are relative to prefs::kRipplePrefPrefix ("ripple.").
      await call('setPref', 'services.enabled', enabled);
      await call('setPref', 'services.user_consented', true);
      if (enabled) send('acceptLatestSchema');
    },
    finish: (payload) => send('finishOnboarding', [payload]),
  };
}

// ---------------------------------------------------------------------------
// Mock (vite dev server)

function createMockBridge(): Bridge {
  const importCbs = new Set<(e: ImportEvent) => void>();
  const statusCbs = new Set<(s: 'inProgress' | 'succeeded' | 'failed') => void>();
  const wait = (ms: number) => new Promise((r) => setTimeout(r, ms));
  const log = (...a: unknown[]) => console.info('[onboarding mock]', ...a);
  const all = { history: true, favorites: true, passwords: true, search: true, autofillFormData: true };

  return {
    native: false,
    async getBrowsers() {
      await wait(250);
      return [
        { index: 0, name: 'Arc', profileName: 'Default', ...all },
        { index: 1, name: 'Google Chrome', profileName: 'Work', ...all },
        { index: 2, name: 'Google Chrome', profileName: 'Personal', ...all },
        { index: 3, name: 'Safari', profileName: '', ...all, autofillFormData: false },
        { index: 4, name: 'Mozilla Firefox', profileName: 'default-release', ...all },
        { index: 5, name: 'Brave', profileName: 'Default', ...all },
        { index: 6, name: 'Microsoft Edge', profileName: 'Default', ...all },
      ];
    },
    async getDefaultBrowserName() {
      return 'Google Chrome';
    },
    // The preview has no access to the OS, so the page's own artwork shows.
    async getAppIcons() {
      return {};
    },
    startImport(profile, items) {
      log('import', profile.name, items);
      statusCbs.forEach((cb) => cb('inProgress'));
      importCbs.forEach((cb) => cb({ event: 'ImportStarted' }));
      const order = [ImportItem.PASSWORDS, ImportItem.HISTORY, ImportItem.FAVORITES, ImportItem.SEARCH_ENGINES, ImportItem.AUTOFILL_FORM_DATA].filter(
        (i) => items & i,
      );
      let t = 300;
      for (const item of order) {
        setTimeout(() => importCbs.forEach((cb) => cb({ event: 'ImportItemStarted', item })), t);
        t += 900 + Math.random() * 900;
        setTimeout(() => importCbs.forEach((cb) => cb({ event: 'ImportItemEnded', item })), t);
      }
      setTimeout(() => {
        importCbs.forEach((cb) => cb({ event: 'ImportEnded' }));
        statusCbs.forEach((cb) => cb('succeeded'));
      }, t + 200);
    },
    onImport(cb) {
      importCbs.add(cb);
      return () => importCbs.delete(cb);
    },
    onImportStatus(cb) {
      statusCbs.add(cb);
      return () => statusCbs.delete(cb);
    },
    async getTopSites() {
      await wait(200);
      return [
        { url: 'https://mail.google.com/', title: 'Gmail' },
        { url: 'https://github.com/', title: 'GitHub' },
        { url: 'https://linear.app/', title: 'Linear' },
        { url: 'https://www.notion.so/', title: 'Notion' },
        { url: 'https://app.slack.com/', title: 'Slack' },
        { url: 'https://calendar.google.com/', title: 'Google Calendar' },
        { url: 'https://www.figma.com/', title: 'Figma' },
        { url: 'https://www.youtube.com/', title: 'YouTube' },
        { url: 'https://news.ycombinator.com/', title: 'Hacker News' },
      ];
    },
    async getAgentClis() {
      await wait(400);
      return { codex: true, opencode: false, antigravity: true };
    },
    async getSearchEngines() {
      return [
        { id: 'duckduckgo', name: 'DuckDuckGo', default: true },
        { id: 'google', name: 'Google', default: false },
        { id: 'bing', name: 'Bing', default: false },
        { id: 'perplexity', name: 'Perplexity', default: false },
      ];
    },
    setSearchEngine: (id) => log('search engine', id),
    isDefaultBrowser: async () => false,
    setDefaultBrowser: () => log('set default browser'),
    setLaunchAtLogin: (v) => log('launch at login', v),
    addToDock: () => log('add to dock'),
    setServicesConsent: async (v) => log('services', v),
    finish: (p) => log('finish', p),
  };
}

export const bridge: Bridge =
  typeof window.chrome?.send === 'function'
    ? createNativeBridge(window.chrome.send.bind(window.chrome))
    : createMockBridge();
