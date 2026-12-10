import {
  Alert02Icon,
  ArrowDown01Icon,
  ArrowLeft01Icon,
  ArrowUp01Icon,
  Attachment01Icon,
  BrowserIcon,
  Cancel01Icon,
  CheckmarkCircle02Icon,
  CodeIcon,
  CommandLineIcon,
  ComputerIcon,
  CpuIcon,
  Edit02Icon,
  File02Icon,
  Folder01Icon,
  FolderAddIcon,
  GitBranchIcon,
  Globe02Icon,
  Layers01Icon,
  LayoutLeftIcon,
  Message01Icon,
  Moon02Icon,
  MoreHorizontalIcon,
  PauseIcon,
  PinIcon,
  PlayIcon,
  PlusSignIcon,
  RotateLeft01Icon,
  Settings02Icon,
  ShieldKeyIcon,
  SquareSlashIcon,
  Sun01Icon,
  Tick02Icon,
  ViewIcon,
  ViewOffIcon,
} from '@hugeicons/core-free-icons';
import {
  ArrowUp,
  Lightning,
  Vault as PhosphorVault,
} from '@phosphor-icons/react';
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import VaultPanel from './VaultPanel';
import { Badge } from './components/ui/Badge';
import { ProviderBrandIcon } from './components/ui/BrandIcon';
import { Button } from './components/ui/Button';
import { Input } from './components/ui/Controls';
import { FolderDropdown } from './components/ui/FolderDropdown';
import { AppIcon } from './components/ui/Icon';
import { ModelDropdown } from './components/ui/ModelDropdown';
import { UsageLimitsRing } from './components/ui/UsageLimitsRing';
import { useTheme, type ThemePreference } from './lib/theme';
import { cn } from './lib/utils';
import type {
  AgentEvent,
  ProviderAuthStatus,
  ProviderId,
  ThreadMetadata,
} from './types';

const PROVIDERS: Array<{
  id: ProviderId;
  label: string;
  badgeColor: string;
}> = [
  { id: 'claude-code', label: 'Claude Code', badgeColor: 'bg-orange-500' },
  { id: 'opencode', label: 'OpenCode', badgeColor: 'bg-emerald-500' },
  { id: 'codex', label: 'Codex', badgeColor: 'bg-sky-500' },
  { id: 'antigravity', label: 'Antigravity', badgeColor: 'bg-violet-500' },
];

const SLASH_COMMANDS: Array<{ name: string; desc: string }> = [
  { name: 'qa-staging', desc: 'Verify staging login & checkout flow' },
  { name: 'triage-ci', desc: 'Inspect failing CI tests and logs' },
  { name: 'release-check', desc: 'Run pre-release verification checklist' },
  { name: 'mcp', desc: 'Inspect connected Ripplewright MCP tools' },
  { name: 'rewind', desc: 'Roll back to pre-turn checkpoint' },
  { name: 'btw', desc: 'Ask a quick side question in context' },
];

type PermissionModeId = 'auto' | 'manual' | 'bypass' | 'ask-only';

const PERMISSION_MODES: Array<{
  id: PermissionModeId;
  label: string;
  desc: string;
}> = [
  {
    id: 'auto',
    label: 'Auto',
    desc: 'Asks before sensitive actions',
  },
  {
    id: 'manual',
    label: 'Manual',
    desc: 'Asks before each action',
  },
  {
    id: 'bypass',
    label: 'Bypass permissions',
    desc: 'Skips permission prompts',
  },
  {
    id: 'ask-only',
    label: 'Ask only',
    desc: 'Answers without making changes',
  },
];

const ENV = (import.meta as unknown as { env?: Record<string, string> }).env;
const RPC_URL = ENV?.VITE_RIPPLE_RPC_URL ?? '/rpc';
const DEV_TOKEN = ENV?.VITE_RIPPLE_RPC_TOKEN ?? '';

export default function App() {
  const { theme, isDark, setTheme, toggleDark } = useTheme();
  const [token, setToken] = useState(
    () => localStorage.getItem('ripple_rpc_token') || DEV_TOKEN,
  );
  const [showToken, setShowToken] = useState(false);
  const [showSettings, setShowSettings] = useState(false);
  const [showChatMenu, setShowChatMenu] = useState(false);
  const [heroMode, setHeroMode] = useState<'agent' | 'search'>('agent');
  const [showMoveToSubmenu, setShowMoveToSubmenu] = useState(false);
  const moveToTimerRef = useRef<number | null>(null);
  const [isEditingTitle, setIsEditingTitle] = useState(false);
  const [draftTitle, setDraftTitle] = useState('');
  const [sidebarOpen, setSidebarOpen] = useState(true);
  const [activeView, setActiveView] = useState<'chat' | 'vault'>('chat');
  const [permissionMode, setPermissionMode] =
    useState<PermissionModeId>('auto');
  const [showCommandMenu, setShowCommandMenu] = useState(false);
  const [commandMenuView, setCommandMenuView] = useState<
    'root' | 'attach' | 'permission' | 'slash' | 'mcp'
  >('root');
  const [hoveredSlashCmd, setHoveredSlashCmd] = useState<{
    name: string;
    desc: string;
    top: number;
  } | null>(null);
  const [attachSource, setAttachSource] = useState<'tabs' | 'files'>('tabs');
  const [commandSearch, setCommandSearch] = useState('');
  const [showSlashMenu, setShowSlashMenu] = useState(false);
  const [slashIndex, setSlashIndex] = useState(0);
  const [attachments, setAttachments] = useState<
    Array<{ id: string; kind: 'tab' | 'file'; label: string; detail: string }>
  >([]);
  const [openTabs, setOpenTabs] = useState<
    Array<{
      id: string;
      title: string;
      url: string;
      domain: string;
      active?: boolean;
    }>
  >([]);
  const commandMenuRef = useRef<HTMLDivElement>(null);
  const slashMenuRef = useRef<HTMLDivElement>(null);
  const plusBtnRef = useRef<HTMLButtonElement>(null);
  const fileInputRef = useRef<HTMLInputElement>(null);
  const promptInputRef = useRef<HTMLTextAreaElement>(null);
  const messagesEndRef = useRef<HTMLDivElement>(null);
  const chatMenuRef = useRef<HTMLDivElement>(null);
  const simulatedEventsRef = useRef<Record<string, AgentEvent[]>>({});

  useEffect(() => {
    if (!showCommandMenu) {
      setCommandMenuView('root');
      setAttachSource('tabs');
      return;
    }
    const onPointerDown = (e: PointerEvent) => {
      const target = e.target as Node;
      if (
        commandMenuRef.current?.contains(target) ||
        plusBtnRef.current?.contains(target)
      ) {
        return;
      }
      setShowCommandMenu(false);
    };
    const onKeyDown = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setShowCommandMenu(false);
    };
    document.addEventListener('pointerdown', onPointerDown);
    document.addEventListener('keydown', onKeyDown);
    return () => {
      document.removeEventListener('pointerdown', onPointerDown);
      document.removeEventListener('keydown', onKeyDown);
    };
  }, [showCommandMenu]);

  useEffect(() => {
    if (!showCommandMenu || commandMenuView !== 'permission') return;
    const onKeyDown = (e: KeyboardEvent) => {
      const idx = ['1', '2', '3', '4'].indexOf(e.key);
      if (idx === -1) return;
      const mode = PERMISSION_MODES[idx];
      if (!mode) return;
      e.preventDefault();
      setPermissionMode(mode.id);
      setCommandMenuView('root');
    };
    document.addEventListener('keydown', onKeyDown);
    return () => document.removeEventListener('keydown', onKeyDown);
  }, [showCommandMenu, commandMenuView]);

  useEffect(() => {
    if (!showSlashMenu) return;
    const onPointerDown = (e: PointerEvent) => {
      const target = e.target as Node;
      if (
        slashMenuRef.current?.contains(target) ||
        promptInputRef.current?.contains(target)
      ) {
        return;
      }
      setShowSlashMenu(false);
    };
    document.addEventListener('pointerdown', onPointerDown);
    return () => document.removeEventListener('pointerdown', onPointerDown);
  }, [showSlashMenu]);

  useEffect(() => {
    if (!showChatMenu) return;
    const onPointerDown = (e: PointerEvent) => {
      const target = e.target as Node;
      if (chatMenuRef.current?.contains(target)) return;
      setShowChatMenu(false);
    };
    const onKeyDown = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setShowChatMenu(false);
    };
    document.addEventListener('pointerdown', onPointerDown);
    document.addEventListener('keydown', onKeyDown);
    return () => {
      document.removeEventListener('pointerdown', onPointerDown);
      document.removeEventListener('keydown', onKeyDown);
    };
  }, [showChatMenu]);

  useEffect(() => {
    if (!showCommandMenu || commandMenuView !== 'attach') return;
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
                active: t.active,
              };
            }),
        );
      });
      return;
    }

    setOpenTabs([
      {
        id: 'tab-current',
        title: document.title || 'Ripple Agent',
        url: window.location.href,
        domain: window.location.host || '127.0.0.1:4281',
        active: true,
      },
      {
        id: 'tab-github',
        title: 'Pull requests · Ripple Browser',
        url: 'https://github.com/ripple-browser/ripple/pulls',
        domain: 'github.com',
      },
      {
        id: 'tab-figma',
        title: 'Sidebar v4 – Design System',
        url: 'https://www.figma.com/file/ripple-ui',
        domain: 'figma.com',
      },
      {
        id: 'tab-mdn',
        title: 'Credential Management API',
        url: 'https://developer.mozilla.org/en-US/docs/Web/API/Credential_Management_API',
        domain: 'developer.mozilla.org',
      },
      {
        id: 'tab-staging',
        title: 'Staging Deployment Logs',
        url: 'https://vercel.com/ripple/staging',
        domain: 'vercel.com',
      },
    ]);
  }, [showCommandMenu, commandMenuView]);

  const [threads, setThreads] = useState<ThreadMetadata[]>([]);
  const [activeThreadId, setActiveThreadId] = useState<string | null>(null);
  const [events, setEvents] = useState<AgentEvent[]>([]);
  const [provider, setProvider] = useState<ProviderId>('claude-code');
  const [selectedModel, setSelectedModel] = useState<string | undefined>(
    'claude-sonnet-5-5',
  );
  const [authStatuses, setAuthStatuses] = useState<ProviderAuthStatus[]>([]);
  const [resolvedApprovals, setResolvedApprovals] = useState<
    Record<string, 'approved' | 'denied'>
  >({});
  const [prompt, setPrompt] = useState('');
  const [paused, setPaused] = useState(false);

  const [pinnedIds, setPinnedIds] = useState<string[]>(() => {
    try {
      return JSON.parse(localStorage.getItem('ripple_pinned_threads') ?? '[]');
    } catch {
      return [];
    }
  });
  const [threadFolders, setThreadFolders] = useState<Record<string, string>>(
    () => {
      try {
        return JSON.parse(localStorage.getItem('ripple_thread_folders') ?? '{}');
      } catch {
        return {};
      }
    },
  );
  const [customFolders, setCustomFolders] = useState<string[]>(() => {
    try {
      return JSON.parse(localStorage.getItem('ripple_custom_folders') ?? '[]');
    } catch {
      return [];
    }
  });
  const [collapsedFolders, setCollapsedFolders] = useState<
    Record<string, boolean>
  >({});
  const [addingFolder, setAddingFolder] = useState(false);
  const [newFolderName, setNewFolderName] = useState('');
  const [selectedFolder, setSelectedFolder] = useState('Chats');
  const [rowMenuId, setRowMenuId] = useState<string | null>(null);

  const activeThread = useMemo(
    () => threads.find((t) => t.threadId === activeThreadId) ?? null,
    [threads, activeThreadId],
  );

  const tokenStats = useMemo(() => {
    let input = 0;
    let output = 0;
    let cached = 0;
    for (const evt of events) {
      if (evt.type === 'turn.completed' && evt.usage) {
        input += evt.usage.inputTokens;
        output += evt.usage.outputTokens;
        cached += evt.usage.cachedTokens ?? 0;
      }
    }
    return { input, output, cached };
  }, [events]);

  const headers = useMemo(
    () => ({
      'Content-Type': 'application/json',
      Authorization: `Bearer ${token}`,
    }),
    [token],
  );

  useEffect(() => {
    if (!token) return;
    localStorage.setItem('ripple_rpc_token', token);
    fetch(`${RPC_URL}/threads`, { headers })
      .then((r) => (r.ok ? r.json() : { threads: [] }))
      .then((data) => setThreads(data.threads ?? []))
      .catch(() => undefined);

    fetch(`${RPC_URL}/providers/auth`, { headers })
      .then((r) => (r.ok ? r.json() : { providers: [] }))
      .then((data) => setAuthStatuses(data.providers ?? []))
      .catch(() => undefined);
  }, [token, headers]);

  useEffect(() => {
    if (!activeThreadId) {
      setEvents([]);
      return;
    }
    if (activeThreadId.startsWith('local-')) {
      setEvents(simulatedEventsRef.current[activeThreadId] ?? []);
      return;
    }
    if (!token) {
      setEvents([]);
      return;
    }
    fetch(`${RPC_URL}/threads/${activeThreadId}/events`, { headers })
      .then((r) => (r.ok ? r.json() : { events: [] }))
      .then((data) => setEvents(data.events ?? []))
      .catch(() => undefined);

    const wsBase = RPC_URL.startsWith('http')
      ? RPC_URL.replace(/^http/, 'ws')
      : `${location.protocol === 'https:' ? 'wss:' : 'ws:'}//${location.host}${RPC_URL}`;
    const wsUrl = `${wsBase}/?token=${encodeURIComponent(token)}`;
    const ws = new WebSocket(wsUrl);
    ws.onmessage = (msg) => {
      try {
        const parsed = JSON.parse(msg.data) as {
          type?: string;
          event?: AgentEvent;
        };
        if (
          parsed.type === 'agent.event' &&
          parsed.event?.threadId === activeThreadId
        ) {
          setEvents((prev) => [...prev, parsed.event!]);
        }
      } catch {
        // Ignore malformed frames
      }
    };
    return () => ws.close();
  }, [token, activeThreadId, headers]);

  useEffect(() => {
    messagesEndRef.current?.scrollIntoView({ behavior: 'smooth' });
  }, [events.length]);

  async function ensureThread(titleHint?: string): Promise<string | null> {
    if (activeThreadId) return activeThreadId;
    const res = await fetch(`${RPC_URL}/threads`, {
      method: 'POST',
      headers,
      body: JSON.stringify({
        title: titleHint?.slice(0, 48) || `Chat ${threads.length + 1}`,
        repoPath: '.',
        provider,
      }),
    });
    if (!res.ok) return null;
    const data = (await res.json()) as { thread: ThreadMetadata };
    setThreads((prev) => [data.thread, ...prev]);
    setActiveThreadId(data.thread.threadId);
    if (selectedFolder !== 'Chats') {
      assignThreadFolder(data.thread.threadId, selectedFolder);
    }
    return data.thread.threadId;
  }

  async function handleNewChat() {
    setActiveView('chat');
    setActiveThreadId(null);
    setEvents([]);
  }

  function appendSimulatedEvents(threadId: string, nextEvents: AgentEvent[]) {
    const updated = [
      ...(simulatedEventsRef.current[threadId] ?? []),
      ...nextEvents,
    ];
    simulatedEventsRef.current[threadId] = updated;
    setActiveThreadId((curr) => {
      if (curr === threadId || curr === null) {
        setEvents(updated);
      }
      return curr;
    });
  }

  function simulateTurn(threadId: string, rawPrompt: string, isNew: boolean) {
    const now = Date.now();
    if (isNew) {
      const simThread: ThreadMetadata = {
        threadId,
        title: rawPrompt.slice(0, 48) || `Chat ${threads.length + 1}`,
        repoPath: '.',
        containerId: 'local',
        provider,
        model: selectedModel,
        createdAt: now,
        updatedAt: now,
      };
      setThreads((prev) => [simThread, ...prev]);
      setActiveThreadId(threadId);
      if (selectedFolder !== 'Chats') {
        assignThreadFolder(threadId, selectedFolder);
      }
    } else {
      setThreads((prev) =>
        prev.map((t) =>
          t.threadId === threadId ? { ...t, updatedAt: now } : t,
        ),
      );
    }

    const startEvent: AgentEvent = {
      id: `evt-${now}-start`,
      parentId: null,
      threadId,
      timestamp: now,
      type: 'turn.start',
      provider,
      model: selectedModel,
      prompt: rawPrompt,
    };
    appendSimulatedEvents(threadId, [startEvent]);

    setTimeout(() => {
      const replyNow = Date.now();
      const modelLabel = selectedModel ?? provider;
      const replyEvent: AgentEvent = {
        id: `evt-${replyNow}-reply`,
        parentId: startEvent.id,
        threadId,
        timestamp: replyNow,
        type: 'message.delta',
        provider,
        delta: `Simulated ${modelLabel}${permissionMode === 'ask-only' ? ' (ask only)' : ''} response:\n\nReceived "${rawPrompt}". Connect an RPC token in Connection settings to stream live orchestrator turns.`,
      };
      const doneEvent: AgentEvent = {
        id: `evt-${replyNow + 1}-done`,
        parentId: replyEvent.id,
        threadId,
        timestamp: replyNow + 1,
        type: 'turn.completed',
        usage: {
          inputTokens: Math.max(48, rawPrompt.length * 4),
          outputTokens: 96,
          cachedTokens: 32,
        },
      };
      appendSimulatedEvents(threadId, [replyEvent, doneEvent]);
    }, 320);
  }

  async function handleSendTurn() {
    const attachmentText = attachments
      .map((a) => (a.kind === 'tab' ? `@tab:${a.label}` : `@file:${a.label}`))
      .join(' ');
    const rawPrompt = [attachmentText, prompt.trim()].filter(Boolean).join(' ');
    if (!rawPrompt) return;
    const prefix =
      permissionMode === 'ask-only' ? '[mode:ask] ' : '';
    const text = `${prefix}${rawPrompt}`;
    setPrompt('');
    setAttachments([]);
    if (promptInputRef.current) {
      promptInputRef.current.style.height = 'auto';
    }
    setShowCommandMenu(false);

    if (!token || activeThreadId?.startsWith('local-')) {
      const simId = activeThreadId ?? `local-${Date.now()}`;
      simulateTurn(simId, rawPrompt, !activeThreadId);
      return;
    }

    try {
      const targetId = await ensureThread(rawPrompt);
      if (!targetId) {
        const simId = activeThreadId ?? `local-${Date.now()}`;
        simulateTurn(simId, rawPrompt, !activeThreadId);
        return;
      }
      const res = await fetch(`${RPC_URL}/threads/${targetId}/turns`, {
        method: 'POST',
        headers,
        body: JSON.stringify({
          prompt: text,
          provider,
          model: selectedModel,
        }),
      });
      if (!res.ok) {
        simulateTurn(`local-${Date.now()}`, rawPrompt, true);
      }
    } catch {
      const simId = activeThreadId ?? `local-${Date.now()}`;
      simulateTurn(simId, rawPrompt, !activeThreadId);
    }
  }

  async function handleApproval(approvalId: string, approved: boolean) {
    const res = await fetch(`${RPC_URL}/approvals/${approvalId}`, {
      method: 'POST',
      headers,
      body: JSON.stringify({ approved }),
    });
    if (res.ok) {
      setResolvedApprovals((prev) => ({
        ...prev,
        [approvalId]: approved ? 'approved' : 'denied',
      }));
    }
  }

  async function handleRollback(checkpointId: string) {
    if (!activeThreadId) return;
    await fetch(`${RPC_URL}/threads/${activeThreadId}/rollback`, {
      method: 'POST',
      headers,
      body: JSON.stringify({ checkpointId }),
    });
  }

  async function handleTogglePause() {
    if (!activeThreadId) return;
    const endpoint = paused ? 'resume' : 'pause';
    await fetch(`${RPC_URL}/threads/${activeThreadId}/${endpoint}`, {
      method: 'POST',
      headers,
    });
    setPaused(!paused);
  }

  function togglePinThread(threadId: string) {
    setPinnedIds((prev) => {
      const next = prev.includes(threadId)
        ? prev.filter((id) => id !== threadId)
        : [threadId, ...prev];
      localStorage.setItem('ripple_pinned_threads', JSON.stringify(next));
      return next;
    });
    setRowMenuId(null);
  }

  function assignThreadFolder(threadId: string, folder: string) {
    setThreadFolders((prev) => {
      const next = { ...prev, [threadId]: folder };
      localStorage.setItem('ripple_thread_folders', JSON.stringify(next));
      return next;
    });
    setRowMenuId(null);
  }

  function createFolder() {
    const trimmed = newFolderName.trim();
    if (!trimmed) {
      setAddingFolder(false);
      return;
    }
    setCustomFolders((prev) => {
      const next = prev.includes(trimmed) ? prev : [...prev, trimmed];
      localStorage.setItem('ripple_custom_folders', JSON.stringify(next));
      return next;
    });
    setNewFolderName('');
    setAddingFolder(false);
  }

  function folderForThread(t: ThreadMetadata): string {
    if (threadFolders[t.threadId]) return threadFolders[t.threadId];
    if (!t.repoPath || t.repoPath === '.') return 'Ripple Browser';
    const parts = t.repoPath.split(/[\\/]/).filter(Boolean);
    return parts[parts.length - 1] || 'Ripple Browser';
  }

  function formatChatTime(ts: number): string {
    const d = new Date(ts);
    const now = new Date();
    const sameDay =
      d.getFullYear() === now.getFullYear() &&
      d.getMonth() === now.getMonth() &&
      d.getDate() === now.getDate();
    if (sameDay) {
      return d.toLocaleTimeString([], {
        hour: '2-digit',
        minute: '2-digit',
        hour12: false,
      });
    }
    const diffDays = (now.getTime() - d.getTime()) / (1000 * 60 * 60 * 24);
    if (diffDays < 7) {
      return d.toLocaleDateString([], { weekday: 'short' });
    }
    return d.toLocaleDateString([], { month: 'short', day: 'numeric' });
  }

  function removeCustomFolder(folderName: string) {
    setCustomFolders((prev) => {
      const next = prev.filter((f) => f !== folderName);
      localStorage.setItem('ripple_custom_folders', JSON.stringify(next));
      return next;
    });
  }

  const pinnedThreads = useMemo(
    () => threads.filter((t) => pinnedIds.includes(t.threadId)),
    [threads, pinnedIds],
  );

  const folderGroups = useMemo(() => {
    const groups = new Map<string, ThreadMetadata[]>();
    for (const name of customFolders) {
      groups.set(name, []);
    }
    for (const t of threads) {
      if (pinnedIds.includes(t.threadId)) continue;
      const folder = threadFolders[t.threadId];
      if (!folder) continue;
      const list = groups.get(folder) ?? [];
      list.push(t);
      groups.set(folder, list);
    }
    return Array.from(groups.entries());
  }, [threads, pinnedIds, threadFolders, customFolders]);

  const unfolderedThreads = useMemo(
    () =>
      threads.filter(
        (t) =>
          !pinnedIds.includes(t.threadId) && !threadFolders[t.threadId],
      ),
    [threads, pinnedIds, threadFolders],
  );

  const allFolderNames = useMemo(
    () =>
      Array.from(
        new Set([
          'Chats',
          ...customFolders,
          ...folderGroups.map(([name]) => name),
        ]),
      ),
    [customFolders, folderGroups],
  );

  const showEmptyHero = activeView === 'chat' && events.length === 0;

  useEffect(() => {
    if (!showEmptyHero) return;
    const onKeyDown = (e: KeyboardEvent) => {
      if (e.metaKey || e.ctrlKey || e.altKey) return;
      const target = e.target as HTMLElement | null;
      if (
        target &&
        (target.tagName === 'INPUT' ||
          target.tagName === 'TEXTAREA' ||
          target.isContentEditable)
      ) {
        return;
      }
      const key = e.key.toLowerCase();
      if (key === 'a') {
        e.preventDefault();
        setHeroMode('agent');
      } else if (key === 's') {
        e.preventDefault();
        setHeroMode('search');
      }
    };
    document.addEventListener('keydown', onKeyDown);
    return () => document.removeEventListener('keydown', onKeyDown);
  }, [showEmptyHero]);

  function renderComposer() {
    const q = commandSearch.trim().toLowerCase();
    const slashMatch = prompt.match(/^\/([^\s]*)$/);
    const slashQuery = slashMatch ? slashMatch[1].toLowerCase() : '';
    const filteredSlashCommands = SLASH_COMMANDS.filter(
      (cmd) =>
        !slashQuery ||
        cmd.name.toLowerCase().includes(slashQuery) ||
        cmd.desc.toLowerCase().includes(slashQuery),
    );
    const activeSlashCmd =
      filteredSlashCommands[
        Math.min(slashIndex, Math.max(0, filteredSlashCommands.length - 1))
      ] ?? null;

    const filteredTabs = openTabs.filter(
      (tab) =>
        !q ||
        tab.title.toLowerCase().includes(q) ||
        tab.domain.toLowerCase().includes(q),
    );
    const selectedPermission =
      PERMISSION_MODES.find((mode) => mode.id === permissionMode) ??
      PERMISSION_MODES[0];

    function applySlashCommand(name: string) {
      setPrompt(`/${name} `);
      setShowSlashMenu(false);
      setSlashIndex(0);
      requestAnimationFrame(() => promptInputRef.current?.focus());
    }

    function openAttachMenu() {
      setCommandMenuView('attach');
      setAttachSource('tabs');
      setCommandSearch('');
    }

    function openPermissionMenu() {
      setCommandMenuView('permission');
    }

    function openSlashSubmenu() {
      setCommandMenuView('slash');
      setHoveredSlashCmd(null);
    }

    function openMcpMenu() {
      setCommandMenuView('mcp');
    }

    function renderPermissionMenu() {
      return (
        <div className="max-h-72 overflow-y-auto p-1.5 space-y-0.5">
          {PERMISSION_MODES.map((mode, idx) => {
            const active = permissionMode === mode.id;
            return (
              <button
                key={mode.id}
                type="button"
                onClick={() => {
                  setPermissionMode(mode.id);
                  setCommandMenuView('root');
                }}
                aria-pressed={active}
                className={cn(
                  'flex w-full flex-col gap-0.5 rounded-lg px-2.5 py-2 text-left hover:bg-zinc-100/90 dark:hover:bg-white/[0.06] cursor-pointer',
                  active && 'bg-zinc-100/80 dark:bg-white/[0.07]',
                )}
              >
                <span className="flex w-full items-center justify-between gap-2 text-xs font-medium text-zinc-800 dark:text-zinc-200">
                  <span className="flex items-center gap-1.5">
                    <kbd className="inline-flex h-4 min-w-[16px] items-center justify-center rounded border border-b-2 border-black/[0.14] bg-zinc-50 px-1 font-mono text-[10px] font-medium leading-none text-zinc-500 dark:border-white/[0.14] dark:bg-white/[0.06] dark:text-zinc-400">
                      {idx + 1}
                    </kbd>
                    <span>{mode.label}</span>
                  </span>
                  {active && (
                    <AppIcon
                      icon={Tick02Icon}
                      size={13}
                      className="text-blue-500"
                    />
                  )}
                </span>
                <span className="text-[11px] leading-snug text-zinc-500 dark:text-zinc-400">
                  {mode.desc}
                </span>
              </button>
            );
          })}
        </div>
      );
    }

    function renderRootCommandMenu() {
      return (
        <div className="p-1.5 space-y-1">
          <div className="space-y-0.5">
            <button
              type="button"
              onClick={openPermissionMenu}
              onMouseEnter={openPermissionMenu}
              className="flex w-full items-center justify-between rounded-lg px-2.5 py-1.5 text-left text-xs text-zinc-700 hover:bg-zinc-100/90 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
              aria-haspopup="menu"
              aria-expanded={commandMenuView === 'permission'}
            >
              <span className="flex items-center gap-2.5">
                <AppIcon icon={ShieldKeyIcon} size={14} />
                <span>Permission</span>
              </span>
              <span className="flex items-center gap-2 text-zinc-400 dark:text-zinc-500">
                <span>{selectedPermission.label}</span>
                <span>›</span>
              </span>
            </button>
            <button
              type="button"
              onClick={openAttachMenu}
              onMouseEnter={openAttachMenu}
              className="flex w-full items-center justify-between rounded-lg px-2.5 py-1.5 text-left text-xs text-zinc-700 hover:bg-zinc-100/90 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
            >
              <span className="flex items-center gap-2.5">
                <AppIcon icon={Attachment01Icon} size={14} />
                <span>Attach</span>
              </span>
              <span className="text-zinc-400 dark:text-zinc-500">›</span>
            </button>
          </div>

          <div className="border-t border-black/[0.05] dark:border-white/[0.06] pt-1 space-y-0.5">
            <button
              type="button"
              onClick={openSlashSubmenu}
              onMouseEnter={openSlashSubmenu}
              className="flex w-full items-center justify-between rounded-lg px-2.5 py-1.5 text-left text-xs text-zinc-700 hover:bg-zinc-100/90 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
              aria-haspopup="menu"
              aria-expanded={commandMenuView === 'slash'}
            >
              <span className="flex items-center gap-2.5">
                <AppIcon icon={SquareSlashIcon} size={14} />
                <span>Commands</span>
              </span>
              <span className="text-zinc-400 dark:text-zinc-500">›</span>
            </button>
            <button
              type="button"
              onClick={openMcpMenu}
              onMouseEnter={openMcpMenu}
              className="flex w-full items-center justify-between rounded-lg px-2.5 py-1.5 text-left text-xs text-zinc-700 hover:bg-zinc-100/90 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
              aria-haspopup="menu"
              aria-expanded={commandMenuView === 'mcp'}
            >
              <span className="flex items-center gap-2.5">
                <AppIcon icon={Layers01Icon} size={14} />
                <span>MCP</span>
              </span>
              <span className="text-zinc-400 dark:text-zinc-500">›</span>
            </button>
          </div>
        </div>
      );
    }

    return (
      <div className="relative w-full">
        <input
          ref={fileInputRef}
          type="file"
          multiple
          className="hidden"
          onChange={(e) => {
            const files = Array.from(e.currentTarget.files ?? []);
            if (files.length > 0) {
              setAttachments((prev) => [
                ...prev,
                ...files.map((f) => ({
                  id: `file-${f.name}-${f.size}-${Date.now()}`,
                  kind: 'file' as const,
                  label: f.name,
                  detail: `${Math.max(1, Math.round(f.size / 1024))} KB`,
                })),
              ]);
              setShowCommandMenu(false);
            }
            e.currentTarget.value = '';
          }}
        />

        {/* Unified Chat Bar (input + bottom controls inside one container) */}
        <div className="ripple-composer-shell flex w-full flex-col rounded-2xl px-3.5 pt-2.5 pb-2">
          {attachments.length > 0 && (
            <div className="mb-2 flex flex-wrap items-center gap-1.5">
              {attachments.map((att) => (
                <span
                  key={att.id}
                  className="inline-flex max-w-[210px] items-center gap-1.5 rounded-lg border border-black/[0.07] bg-zinc-50 px-2 py-0.5 text-[11px] text-zinc-700 dark:border-white/[0.08] dark:bg-white/[0.05] dark:text-zinc-200"
                >
                  <AppIcon
                    icon={att.kind === 'tab' ? Globe02Icon : File02Icon}
                    size={11}
                    className="shrink-0 text-zinc-500 dark:text-zinc-400"
                  />
                  <span className="truncate font-medium">{att.label}</span>
                  <button
                    type="button"
                    onClick={() =>
                      setAttachments((prev) =>
                        prev.filter((item) => item.id !== att.id),
                      )
                    }
                    className="shrink-0 text-zinc-400 hover:text-zinc-700 dark:text-zinc-500 dark:hover:text-zinc-200 cursor-pointer"
                    title="Remove attachment"
                  >
                    <AppIcon icon={Cancel01Icon} size={10} />
                  </button>
                </span>
              ))}
            </div>
          )}

          <textarea
            ref={promptInputRef}
            rows={showEmptyHero ? 2 : 1}
            className={cn(
              'max-h-40 w-full resize-none bg-transparent py-0.5 text-[13.5px] leading-relaxed text-zinc-900 placeholder:text-zinc-400 dark:text-zinc-100 dark:placeholder:text-zinc-500 focus:outline-none',
              showEmptyHero ? 'min-h-[44px]' : 'min-h-[28px]',
            )}
            placeholder={
              showEmptyHero && heroMode === 'search'
                ? 'Search the web or enter URL...'
                : 'Describe a task or ask a question'
            }
            value={prompt}
            onInput={(e) => {
              const el = e.currentTarget;
              el.style.height = 'auto';
              el.style.height = `${Math.min(el.scrollHeight, 160)}px`;
              const val = el.value;
              setPrompt(val);
              if (/^\/[^\s]*$/.test(val)) {
                setShowSlashMenu(true);
                setShowCommandMenu(false);
                setSlashIndex(0);
              } else {
                setShowSlashMenu(false);
              }
            }}
            onKeyDown={(e) => {
              if (showSlashMenu && filteredSlashCommands.length > 0) {
                if (e.key === 'ArrowDown') {
                  e.preventDefault();
                  setSlashIndex(
                    (i) => (i + 1) % filteredSlashCommands.length,
                  );
                  return;
                }
                if (e.key === 'ArrowUp') {
                  e.preventDefault();
                  setSlashIndex(
                    (i) =>
                      (i - 1 + filteredSlashCommands.length) %
                      filteredSlashCommands.length,
                  );
                  return;
                }
                if (e.key === 'Tab' || (e.key === 'Enter' && !e.shiftKey)) {
                  e.preventDefault();
                  const chosen =
                    filteredSlashCommands[
                      Math.min(slashIndex, filteredSlashCommands.length - 1)
                    ];
                  if (chosen) applySlashCommand(chosen.name);
                  return;
                }
              }
              if (e.key === 'Escape') {
                setShowCommandMenu(false);
                setShowSlashMenu(false);
              } else if (
                e.key === 'Enter' &&
                !e.shiftKey &&
                (prompt.trim().length > 0 || attachments.length > 0)
              ) {
                e.preventDefault();
                void handleSendTurn();
              }
            }}
          />

          {/* Bottom Controls Row inside the chat bar */}
          <div className="mt-2 flex items-center justify-between gap-2">
            <div className="flex items-center gap-0.5">
              <button
                ref={plusBtnRef}
                type="button"
                onClick={() => {
                  setCommandSearch('');
                  setShowCommandMenu((v) => !v);
                }}
                className={cn(
                  'bencho-tactile inline-flex h-7 items-center justify-center gap-1.5 rounded-lg text-xs font-medium text-zinc-500 hover:bg-black/[0.045] hover:text-zinc-900 dark:text-zinc-400 dark:hover:bg-white/[0.06] dark:hover:text-zinc-100 cursor-pointer',
                  permissionMode !== 'auto'
                    ? 'border border-black/[0.08] bg-zinc-50 px-2 text-zinc-800 dark:border-white/[0.09] dark:bg-white/[0.05] dark:text-zinc-200'
                    : 'w-7',
                )}
                title={`Permission: ${selectedPermission.label}; modes, skills & context`}
              >
                <AppIcon icon={PlusSignIcon} size={14} />
                {permissionMode !== 'auto' && (
                  <span>{selectedPermission.label}</span>
                )}
              </button>

              {!showEmptyHero && tokenStats.input + tokenStats.output > 0 && (
                <UsageLimitsRing
                  inputTokens={tokenStats.input}
                  outputTokens={tokenStats.output}
                  cachedTokens={tokenStats.cached}
                  placement="top"
                />
              )}

              {showEmptyHero && (
                <FolderDropdown
                  folders={allFolderNames}
                  selectedFolder={
                    activeThread
                      ? (threadFolders[activeThread.threadId] ?? 'Chats')
                      : selectedFolder
                  }
                  onSelectFolder={(fn) => {
                    setSelectedFolder(fn);
                    if (activeThread) {
                      if (fn === 'Chats') {
                        setThreadFolders((prev) => {
                          const next = { ...prev };
                          delete next[activeThread.threadId];
                          localStorage.setItem(
                            'ripple_thread_folders',
                            JSON.stringify(next),
                          );
                          return next;
                        });
                      } else {
                        assignThreadFolder(activeThread.threadId, fn);
                      }
                    }
                  }}
                  onCreateFolder={(fn) => {
                    setCustomFolders((prev) => {
                      const next = prev.includes(fn) ? prev : [...prev, fn];
                      localStorage.setItem(
                        'ripple_custom_folders',
                        JSON.stringify(next),
                      );
                      return next;
                    });
                  }}
                  placement="bottom"
                />
              )}
            </div>

            <div className="flex items-center gap-1.5">
              <ModelDropdown
                provider={provider}
                selectedModel={selectedModel}
                onSelect={(nextProvider, nextModel) => {
                  setProvider(nextProvider);
                  setSelectedModel(nextModel);
                }}
                authStatuses={authStatuses}
                placement={showEmptyHero ? 'bottom' : 'top'}
              />

              <button
                type="button"
                onClick={handleSendTurn}
                disabled={!prompt.trim() && attachments.length === 0}
                className="bencho-tactile flex h-7 w-7 shrink-0 items-center justify-center rounded-full bg-zinc-900 text-white hover:bg-zinc-800 disabled:bg-zinc-200 disabled:text-zinc-400 dark:bg-zinc-100 dark:text-zinc-900 dark:hover:bg-white dark:disabled:bg-white/[0.08] dark:disabled:text-zinc-600 cursor-pointer"
                title="Send"
              >
                <ArrowUp size={14} weight="bold" />
              </button>
            </div>
          </div>
        </div>

        {/* Searchable Command Menu */}
        {showCommandMenu && (
          <div
            ref={commandMenuRef}
            className={cn(
              'absolute left-0 z-30 flex',
              !showEmptyHero || commandMenuView === 'mcp'
                ? 'items-end'
                : 'items-start',
              showEmptyHero ? 'top-full mt-2' : 'bottom-full mb-2',
            )}
          >
            {commandMenuView !== 'root' && (
              <div className="ripple-card ripple-popover w-[220px] shrink-0 overflow-hidden rounded-2xl">
                {renderRootCommandMenu()}
              </div>
            )}
            <div className={commandMenuView !== 'root' ? 'pl-2' : undefined}>
            <div
              className={cn(
                'relative ripple-card ripple-popover shrink-0 rounded-2xl',
                commandMenuView === 'slash'
                  ? 'w-[210px]'
                  : commandMenuView === 'root'
                    ? 'w-[220px] overflow-hidden'
                    : 'w-[264px] overflow-hidden',
              )}
            >
            {commandMenuView === 'attach' ? (
              <>
                <div className="p-1.5 space-y-1.5">
                  {/* Files | Tabs segmented switcher */}
                  <div className="grid grid-cols-2 gap-1 rounded-xl border border-black/[0.06] bg-zinc-100/80 p-0.5 dark:border-white/[0.07] dark:bg-[#14161a]">
                    <button
                      type="button"
                      onClick={() => setAttachSource('files')}
                      className={cn(
                        'bencho-tactile flex items-center justify-center gap-1.5 rounded-lg py-1.5 text-xs font-medium cursor-pointer',
                        attachSource === 'files'
                          ? 'border border-black/[0.06] bg-white text-zinc-900 dark:border-white/[0.08] dark:bg-[#242830] dark:text-zinc-100'
                          : 'border border-transparent text-zinc-500 hover:text-zinc-800 dark:text-zinc-400 dark:hover:text-zinc-200',
                      )}
                    >
                      <AppIcon icon={File02Icon} size={13} />
                      <span>Files</span>
                    </button>
                    <button
                      type="button"
                      onClick={() => setAttachSource('tabs')}
                      className={cn(
                        'bencho-tactile flex items-center justify-center gap-1.5 rounded-lg py-1.5 text-xs font-medium cursor-pointer',
                        attachSource === 'tabs'
                          ? 'border border-black/[0.06] bg-white text-zinc-900 dark:border-white/[0.08] dark:bg-[#242830] dark:text-zinc-100'
                          : 'border border-transparent text-zinc-500 hover:text-zinc-800 dark:text-zinc-400 dark:hover:text-zinc-200',
                      )}
                    >
                      <AppIcon icon={BrowserIcon} size={13} />
                      <span>Tabs</span>
                    </button>
                  </div>

                  {attachSource === 'tabs' ? (
                    <div className="h-52 overflow-y-auto space-y-0.5">
                      {filteredTabs.map((tab) => {
                        const attached = attachments.some(
                          (a) => a.id === tab.id,
                        );
                        return (
                          <button
                            key={tab.id}
                            type="button"
                            onClick={() => {
                              setAttachments((prev) =>
                                prev.some((a) => a.id === tab.id)
                                  ? prev.filter((a) => a.id !== tab.id)
                                  : [
                                      ...prev,
                                      {
                                        id: tab.id,
                                        kind: 'tab',
                                        label: tab.title,
                                        detail: tab.domain,
                                      },
                                    ],
                              );
                              setShowCommandMenu(false);
                            }}
                            className={cn(
                              'flex w-full items-center justify-between gap-2 rounded-lg px-2 py-1.5 text-left text-xs hover:bg-zinc-100/90 dark:hover:bg-white/[0.06] cursor-pointer',
                              attached && 'bg-zinc-100/80 dark:bg-white/[0.07]',
                            )}
                          >
                            <span className="flex min-w-0 items-center gap-2">
                              <AppIcon
                                icon={Globe02Icon}
                                size={13}
                                className="shrink-0 text-zinc-500 dark:text-zinc-400"
                              />
                              <span className="min-w-0">
                                <span className="block truncate font-medium text-zinc-800 dark:text-zinc-200">
                                  {tab.title}
                                </span>
                                <span className="block truncate text-[10.5px] text-zinc-400 dark:text-zinc-500">
                                  {tab.domain}
                                </span>
                              </span>
                            </span>
                            <span className="flex shrink-0 items-center gap-1.5">
                              {tab.active && (
                                <span
                                  className="h-1.5 w-1.5 rounded-full bg-emerald-500"
                                  title="Current tab"
                                />
                              )}
                              {attached && (
                                <AppIcon
                                  icon={Tick02Icon}
                                  size={12}
                                  className="text-zinc-700 dark:text-zinc-200"
                                />
                              )}
                            </span>
                          </button>
                        );
                      })}
                      {filteredTabs.length === 0 && (
                        <div className="px-2 py-3 text-center text-[11px] text-zinc-400 dark:text-zinc-500">
                          No matching open tabs
                        </div>
                      )}
                    </div>
                  ) : (
                    <div className="h-52 flex flex-col">
                      <div className="flex h-full w-full flex-col items-center justify-center gap-2.5 rounded-xl border border-dashed border-black/[0.16] px-4 py-4 text-center dark:border-white/[0.16]">
                        <AppIcon
                          icon={File02Icon}
                          size={22}
                          className="text-zinc-400 dark:text-zinc-500"
                        />
                        <div className="text-xs text-zinc-600 dark:text-zinc-300 leading-relaxed">
                          <div className="font-medium">Drop files here</div>
                          <div className="text-[11px] text-zinc-400 dark:text-zinc-500">
                            or
                          </div>
                        </div>
                        <button
                          type="button"
                          onClick={() => fileInputRef.current?.click()}
                          className="bencho-tactile rounded-lg border border-black/[0.08] bg-white px-2.5 py-1 text-[11px] font-medium text-zinc-800 hover:bg-zinc-50 dark:border-white/[0.1] dark:bg-[#242830] dark:text-zinc-100 dark:hover:bg-[#2b303a] cursor-pointer"
                        >
                          Choose from computer
                        </button>
                      </div>
                    </div>
                  )}
                </div>
              </>
            ) : commandMenuView === 'permission' ? (
              <>
                <div className="border-b border-black/[0.06] px-3 py-2 text-xs font-medium text-zinc-700 dark:border-white/[0.07] dark:text-zinc-200">
                  Permission
                </div>
                {renderPermissionMenu()}
              </>
            ) : commandMenuView === 'slash' ? (
              <>
                <div className="border-b border-black/[0.06] px-3 py-2 text-xs font-medium text-zinc-700 dark:border-white/[0.07] dark:text-zinc-200">
                  Commands
                </div>
                <div
                  className="max-h-56 overflow-y-auto p-1.5 space-y-0.5"
                  onMouseLeave={() => setHoveredSlashCmd(null)}
                >
                  {SLASH_COMMANDS.map((cmd) => (
                    <button
                      key={cmd.name}
                      type="button"
                      onMouseEnter={(e) => {
                        const btn = e.currentTarget;
                        const parent = btn.parentElement;
                        const top =
                          btn.offsetTop - (parent ? parent.scrollTop : 0);
                        setHoveredSlashCmd({ ...cmd, top });
                      }}
                      onClick={() => {
                        setPrompt(`/${cmd.name} `);
                        setShowCommandMenu(false);
                        setHoveredSlashCmd(null);
                        requestAnimationFrame(() => promptInputRef.current?.focus());
                      }}
                      className="flex w-full items-center justify-between gap-2 rounded-lg px-2.5 py-1.5 text-left text-xs text-zinc-700 hover:bg-zinc-100/90 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
                    >
                      <span className="font-medium text-zinc-800 dark:text-zinc-200">
                        /{cmd.name}
                      </span>
                    </button>
                  ))}
                </div>
                {hoveredSlashCmd && (
                  <div
                    style={{ top: `${hoveredSlashCmd.top}px` }}
                    className="ripple-card ripple-popover absolute left-full ml-2 w-[220px] rounded-2xl p-2.5 text-xs z-40 pointer-events-none"
                  >
                    <div className="font-medium text-zinc-800 dark:text-zinc-200">
                      /{hoveredSlashCmd.name}
                    </div>
                    <div className="mt-1 text-[11px] leading-relaxed text-zinc-500 dark:text-zinc-400">
                      {hoveredSlashCmd.desc}
                    </div>
                  </div>
                )}
              </>
            ) : commandMenuView === 'mcp' ? (
              <>
                <div className="border-b border-black/[0.06] px-3 py-2 text-xs font-medium text-zinc-700 dark:border-white/[0.07] dark:text-zinc-200">
                  MCP
                </div>
                <div className="p-1.5 space-y-0.5">
                  <button
                    type="button"
                    onClick={() => {
                      setShowCommandMenu(false);
                      setShowSettings(true);
                    }}
                    className="flex w-full items-center justify-between rounded-lg px-2.5 py-1.5 text-left text-xs text-zinc-700 hover:bg-zinc-100/90 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
                  >
                    <span className="font-medium">Add MCP</span>
                    <span className="text-[11px] text-zinc-400 dark:text-zinc-500">
                      +
                    </span>
                  </button>
                </div>
              </>
            ) : (
              renderRootCommandMenu()
            )}
            </div>
            </div>
          </div>
        )}

        {/* Slash Commands Popup (triggered via `/` or "Slash commands") */}
        {showSlashMenu && filteredSlashCommands.length > 0 && (
          <div
            ref={slashMenuRef}
            className={cn(
              'absolute left-0 z-30 flex items-start gap-2',
              showEmptyHero ? 'top-full mt-2' : 'bottom-full mb-2',
            )}
          >
            <div className="ripple-card w-56 overflow-hidden rounded-2xl p-1.5 space-y-0.5">
              {filteredSlashCommands.map((cmd, idx) => {
                const isSelected = idx === slashIndex;
                return (
                  <button
                    key={cmd.name}
                    type="button"
                    onMouseEnter={() => setSlashIndex(idx)}
                    onClick={() => applySlashCommand(cmd.name)}
                    className={cn(
                      'flex w-full items-center rounded-xl px-2.5 py-1.5 text-left text-xs cursor-pointer',
                      isSelected
                        ? 'bg-zinc-100 font-medium text-zinc-900 dark:bg-white/[0.11] dark:text-zinc-100'
                        : 'text-zinc-700 hover:bg-zinc-50 dark:text-zinc-300 dark:hover:bg-white/[0.05]',
                    )}
                  >
                    <span>{cmd.name}</span>
                  </button>
                );
              })}
            </div>

            {activeSlashCmd && (
              <div className="ripple-card hidden sm:block max-w-[220px] rounded-xl px-3 py-2 text-[11.5px] leading-snug text-zinc-600 dark:text-zinc-300">
                {activeSlashCmd.desc}
              </div>
            )}
          </div>
        )}
      </div>
    );
  }

  return (
    <div
      className={cn(
        'grid h-screen bg-white text-zinc-900 dark:bg-[#16181c] dark:text-zinc-100',
        sidebarOpen ? 'grid-cols-[228px_1fr]' : 'grid-cols-[1fr]',
      )}
    >
      {/* Chats-Only Sidebar (No browser tabs) */}
      {sidebarOpen && (
        <aside className="flex flex-col justify-between border-r border-black/[0.06] bg-[#f7f7f8] dark:border-white/[0.07] dark:bg-[#111215] p-2.5">
          <div className="flex flex-col gap-3 overflow-hidden">
            {/* Top Row */}
            <div className="flex items-center justify-between px-1 pt-0.5">
              <div className="flex items-center gap-2">
                <div className="flex h-6 w-6 items-center justify-center rounded-lg bg-zinc-900 text-white dark:bg-zinc-100 dark:text-zinc-900">
                  <AppIcon fallback={Lightning} size={13} />
                </div>
                <span className="text-xs font-semibold tracking-tight text-zinc-900 dark:text-zinc-100">
                  Ripple Agent
                </span>
              </div>
              <div className="flex items-center gap-0.5">
                <Button
                  variant="ghost"
                  size="icon"
                  onClick={toggleDark}
                  title={isDark ? 'Switch to light mode' : 'Switch to dark mode'}
                >
                  <AppIcon icon={isDark ? Sun01Icon : Moon02Icon} size={14} />
                </Button>
                <Button
                  variant="ghost"
                  size="icon"
                  onClick={() => setSidebarOpen(false)}
                  title="Collapse chat sidebar"
                >
                  <AppIcon icon={LayoutLeftIcon} size={15} />
                </Button>
              </div>
            </div>

            {/* Sidebar Scrollable Body: Boxed Folders + Pinned + Micro-dot CHATS */}
            <div className="flex flex-1 flex-col gap-2.5 overflow-y-auto overflow-x-hidden">
              {addingFolder && (
                <div className="flex items-center gap-1 px-0.5">
                  <Input
                    className="h-7 text-[11.5px]"
                    placeholder="Space name..."
                    value={newFolderName}
                    onChange={(e) => setNewFolderName(e.currentTarget.value)}
                    onKeyDown={(e) => {
                      if (e.key === 'Enter') createFolder();
                      if (e.key === 'Escape') setAddingFolder(false);
                    }}
                  />
                  <Button variant="primary" size="xs" onClick={createFolder}>
                    Add
                  </Button>
                </div>
              )}

              {/* Boxed Folder Cards */}
              {folderGroups.map(([folderName, items]) => {
                const isCollapsed = Boolean(collapsedFolders[folderName]);
                return (
                  <div
                    key={folderName}
                    className="rounded-xl border border-black/[0.06] bg-white/80 p-1.5 dark:border-white/[0.08] dark:bg-white/[0.03]"
                  >
                    <div className="flex items-center justify-between px-1.5 py-1">
                      <button
                        type="button"
                        onClick={() =>
                          setCollapsedFolders((p) => ({
                            ...p,
                            [folderName]: !p[folderName],
                          }))
                        }
                        className="flex min-w-0 items-center gap-1.5 text-[12px] font-medium text-zinc-700 hover:text-zinc-900 dark:text-zinc-300 dark:hover:text-zinc-100 cursor-pointer"
                      >
                        <AppIcon
                          icon={Folder01Icon}
                          size={13}
                          className="shrink-0 text-zinc-400 dark:text-zinc-500"
                        />
                        <span className="truncate">{folderName}</span>
                        <AppIcon
                          icon={isCollapsed ? ArrowDown01Icon : ArrowUp01Icon}
                          size={11}
                          className="shrink-0 text-zinc-400 dark:text-zinc-500"
                        />
                      </button>

                      {items.length > 0 ? (
                        <span className="font-mono text-[10.5px] tabular-nums text-zinc-400 dark:text-zinc-500">
                          {items.length}
                        </span>
                      ) : (
                        <button
                          type="button"
                          onClick={() => removeCustomFolder(folderName)}
                          className="rounded p-0.5 text-zinc-400 hover:text-zinc-700 dark:text-zinc-500 dark:hover:text-zinc-200 cursor-pointer"
                          title="Remove empty space"
                        >
                          <AppIcon icon={Cancel01Icon} size={11} />
                        </button>
                      )}
                    </div>

                    {!isCollapsed && items.length > 0 && (
                      <div className="mt-0.5 space-y-0.5">
                        {items.map((t) => {
                          const active =
                            activeView === 'chat' &&
                            t.threadId === activeThreadId;
                          return (
                            <div key={t.threadId} className="group relative">
                              <div
                                role="button"
                                tabIndex={0}
                                onClick={() => {
                                  setActiveThreadId(t.threadId);
                                  setActiveView('chat');
                                }}
                                onKeyDown={(e) => {
                                  if (e.key === 'Enter' || e.key === ' ') {
                                    e.preventDefault();
                                    setActiveThreadId(t.threadId);
                                    setActiveView('chat');
                                  }
                                }}
                                className={cn(
                                  'bencho-tactile flex w-full items-center justify-between gap-2 rounded-lg px-2 py-1.5 text-left text-[12px] cursor-pointer',
                                  active
                                    ? 'border border-black/[0.08] bg-zinc-50 font-medium text-zinc-900 dark:border-white/[0.1] dark:bg-white/[0.07] dark:text-zinc-100'
                                    : 'border border-transparent text-zinc-700 hover:bg-black/[0.035] hover:text-zinc-900 dark:text-zinc-300 dark:hover:bg-white/[0.05] dark:hover:text-zinc-100',
                                )}
                              >
                                <span className="flex min-w-0 items-center gap-2">
                                  <ProviderBrandIcon
                                    provider={t.provider}
                                    size={13}
                                    neutral
                                  />
                                  <span className="truncate">{t.title}</span>
                                </span>

                                <span className="flex shrink-0 items-center gap-1">
                                  <button
                                    type="button"
                                    onClick={(e) => {
                                      e.stopPropagation();
                                      setRowMenuId((cur) =>
                                        cur === t.threadId ? null : t.threadId,
                                      );
                                    }}
                                    className="opacity-0 group-hover:opacity-100 rounded p-0.5 text-zinc-400 hover:text-zinc-800 dark:text-zinc-500 dark:hover:text-zinc-200 cursor-pointer"
                                  >
                                    <AppIcon
                                      icon={MoreHorizontalIcon}
                                      size={12}
                                    />
                                  </button>
                                </span>
                              </div>

                              {rowMenuId === t.threadId && (
                                <div className="ripple-card absolute right-1 top-8 z-30 w-44 rounded-xl p-1 text-[11.5px]">
                                  <button
                                    type="button"
                                    onClick={() => togglePinThread(t.threadId)}
                                    className="flex w-full items-center gap-2 rounded-lg px-2 py-1 text-left text-zinc-700 hover:bg-zinc-100 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
                                  >
                                    <AppIcon icon={PinIcon} size={12} />
                                    <span>Pin chat</span>
                                  </button>
                                  <button
                                    type="button"
                                    onClick={() => {
                                      setThreadFolders((prev) => {
                                        const next = { ...prev };
                                        delete next[t.threadId];
                                        localStorage.setItem(
                                          'ripple_thread_folders',
                                          JSON.stringify(next),
                                        );
                                        return next;
                                      });
                                      setRowMenuId(null);
                                    }}
                                    className="flex w-full items-center gap-2 rounded-lg px-2 py-1 text-left text-zinc-600 hover:bg-zinc-100 dark:text-zinc-400 dark:hover:bg-white/[0.06] cursor-pointer"
                                  >
                                    <AppIcon icon={Cancel01Icon} size={12} />
                                    <span>Remove from space</span>
                                  </button>
                                </div>
                              )}
                            </div>
                          );
                        })}
                      </div>
                    )}
                  </div>
                );
              })}

              {/* Pinned Unboxed Rows */}
              {pinnedThreads.length > 0 && (
                <div className="space-y-0.5 px-0.5">
                  {pinnedThreads.map((t) => {
                    const active =
                      activeView === 'chat' && t.threadId === activeThreadId;
                    return (
                      <div key={t.threadId} className="group relative">
                        <div
                          role="button"
                          tabIndex={0}
                          onClick={() => {
                            setActiveThreadId(t.threadId);
                            setActiveView('chat');
                          }}
                          onKeyDown={(e) => {
                            if (e.key === 'Enter' || e.key === ' ') {
                              e.preventDefault();
                              setActiveThreadId(t.threadId);
                              setActiveView('chat');
                            }
                          }}
                          className={cn(
                            'bencho-tactile flex w-full items-center justify-between gap-2 rounded-lg px-2 py-1.5 text-left text-[12px] cursor-pointer',
                            active
                              ? 'bg-white font-medium text-zinc-900 border border-black/[0.07] dark:bg-[#242830] dark:text-zinc-100 dark:border-white/[0.08]'
                              : 'text-zinc-700 hover:bg-black/[0.04] hover:text-zinc-900 dark:text-zinc-300 dark:hover:bg-white/[0.05] dark:hover:text-zinc-100',
                          )}
                        >
                          <span className="flex min-w-0 items-center gap-2">
                            <ProviderBrandIcon
                              provider={t.provider}
                              size={13}
                              neutral
                            />
                            <span className="truncate">{t.title}</span>
                          </span>
                          <button
                            type="button"
                            onClick={(e) => {
                              e.stopPropagation();
                              setRowMenuId((cur) =>
                                cur === t.threadId ? null : t.threadId,
                              );
                            }}
                            className="opacity-0 group-hover:opacity-100 shrink-0 rounded p-0.5 text-zinc-400 hover:text-zinc-800 dark:text-zinc-500 dark:hover:text-zinc-200 cursor-pointer"
                          >
                            <AppIcon icon={MoreHorizontalIcon} size={12} />
                          </button>
                        </div>

                        {rowMenuId === t.threadId && (
                          <div className="ripple-card absolute right-1 top-8 z-30 w-40 rounded-xl p-1 text-[11.5px]">
                            <button
                              type="button"
                              onClick={() => togglePinThread(t.threadId)}
                              className="flex w-full items-center gap-2 rounded-lg px-2 py-1 text-left text-zinc-700 hover:bg-zinc-100 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
                            >
                              <AppIcon icon={PinIcon} size={12} />
                              <span>Unpin</span>
                            </button>
                          </div>
                        )}
                      </div>
                    );
                  })}
                </div>
              )}

              {/* CHATS Section with micro-dot grid & timestamps */}
              <div className="ripple-sidebar-dots flex flex-1 flex-col rounded-xl pt-1.5 pb-1">
                <div className="mb-1 flex items-center justify-between px-2">
                  <span className="text-[10px] font-semibold tracking-wider text-zinc-400 dark:text-zinc-500">
                    CHATS
                  </span>
                  <div className="flex items-center gap-0.5">
                    <Button
                      variant="ghost"
                      size="icon"
                      className="h-6 w-6"
                      onClick={() => setAddingFolder((v) => !v)}
                      title="New space"
                    >
                      <AppIcon icon={FolderAddIcon} size={13} />
                    </Button>
                    <Button
                      variant="ghost"
                      size="icon"
                      className="h-6 w-6"
                      onClick={handleNewChat}
                      title="New chat"
                    >
                      <AppIcon icon={Edit02Icon} size={13} />
                    </Button>
                  </div>
                </div>

                <div className="flex-1 space-y-0.5 px-1">
                  {unfolderedThreads.length === 0 ? (
                    <button
                      type="button"
                      onClick={handleNewChat}
                      className={cn(
                        'bencho-tactile flex w-full items-center gap-2 rounded-lg px-2 py-1.5 text-left text-[12px] cursor-pointer',
                        activeView === 'chat' && !activeThreadId
                          ? 'bg-white font-medium text-zinc-900 border border-black/[0.07] dark:bg-white/[0.07] dark:text-zinc-100 dark:border-white/[0.08]'
                          : 'text-zinc-500 hover:text-zinc-900 dark:text-zinc-400 dark:hover:text-zinc-200',
                      )}
                    >
                      <span className="h-3.5 w-[2px] rounded-full bg-zinc-900 dark:bg-zinc-100" />
                      <span>New chat</span>
                    </button>
                  ) : (
                    unfolderedThreads.map((t) => {
                      const active =
                        activeView === 'chat' && t.threadId === activeThreadId;
                      return (
                        <div key={t.threadId} className="group relative">
                          <div
                            role="button"
                            tabIndex={0}
                            onClick={() => {
                              setActiveThreadId(t.threadId);
                              setActiveView('chat');
                            }}
                            onKeyDown={(e) => {
                              if (e.key === 'Enter' || e.key === ' ') {
                                e.preventDefault();
                                setActiveThreadId(t.threadId);
                                setActiveView('chat');
                              }
                            }}
                            className={cn(
                              'bencho-tactile flex w-full items-center justify-between gap-2 rounded-lg px-2 py-1.5 text-left text-[12px] cursor-pointer',
                              active
                                ? 'bg-white font-medium text-zinc-900 border border-black/[0.07] dark:bg-white/[0.07] dark:text-zinc-100 dark:border-white/[0.08]'
                                : 'text-zinc-600 hover:bg-black/[0.035] hover:text-zinc-900 dark:text-zinc-400 dark:hover:bg-white/[0.04] dark:hover:text-zinc-100',
                            )}
                          >
                            <span className="flex min-w-0 items-center gap-2">
                              {active && (
                                <span className="h-3.5 w-[2px] shrink-0 rounded-full bg-zinc-900 dark:bg-zinc-100" />
                              )}
                              <span className="truncate">{t.title}</span>
                            </span>

                            <span className="shrink-0">
                              <span className="font-mono text-[10.5px] tabular-nums text-zinc-400 dark:text-zinc-500 group-hover:hidden">
                                {formatChatTime(t.updatedAt)}
                              </span>
                              <button
                                type="button"
                                onClick={(e) => {
                                  e.stopPropagation();
                                  setRowMenuId((cur) =>
                                    cur === t.threadId ? null : t.threadId,
                                  );
                                }}
                                className="hidden group-hover:inline-flex rounded p-0.5 text-zinc-400 hover:text-zinc-800 dark:text-zinc-500 dark:hover:text-zinc-200 cursor-pointer"
                              >
                                <AppIcon icon={MoreHorizontalIcon} size={12} />
                              </button>
                            </span>
                          </div>

                          {rowMenuId === t.threadId && (
                            <div className="ripple-card absolute right-1 top-8 z-30 w-44 rounded-xl p-1 text-[11.5px]">
                              <button
                                type="button"
                                onClick={() => togglePinThread(t.threadId)}
                                className="flex w-full items-center gap-2 rounded-lg px-2 py-1 text-left text-zinc-700 hover:bg-zinc-100 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
                              >
                                <AppIcon icon={PinIcon} size={12} />
                                <span>Pin chat</span>
                              </button>
                              {allFolderNames.some((fn) => fn !== 'Chats') && (
                                <div className="my-1 border-t border-black/[0.05] dark:border-white/[0.06] pt-1">
                                  <div className="px-2 py-0.5 text-[10px] text-zinc-400 dark:text-zinc-500">
                                    Move to space
                                  </div>
                                  {allFolderNames
                                    .filter((fn) => fn !== 'Chats')
                                    .map((fn) => (
                                      <button
                                        key={fn}
                                        type="button"
                                        onClick={() =>
                                          assignThreadFolder(t.threadId, fn)
                                        }
                                        className="flex w-full items-center gap-2 rounded-lg px-2 py-1 text-left text-zinc-600 hover:bg-zinc-100 dark:text-zinc-400 dark:hover:bg-white/[0.06] dark:hover:text-zinc-200 cursor-pointer"
                                      >
                                        <AppIcon icon={Folder01Icon} size={11} />
                                        <span className="truncate">{fn}</span>
                                      </button>
                                    ))}
                                </div>
                              )}
                            </div>
                          )}
                        </div>
                      );
                    })
                  )}
                </div>
              </div>
            </div>
          </div>

          {/* Bottom Vault & Connection Settings */}
          <div className="space-y-1 border-t border-black/[0.06] dark:border-white/[0.07] pt-2">
            <button
              type="button"
              onClick={() => setActiveView('vault')}
              className={cn(
                'bencho-tactile flex w-full items-center gap-2 rounded-lg px-2 py-1.5 text-left text-[12.5px] cursor-pointer',
                activeView === 'vault'
                  ? 'bg-white font-medium text-zinc-900 border border-black/[0.07] dark:bg-[#242830] dark:text-zinc-100 dark:border-white/[0.08]'
                  : 'text-zinc-600 hover:bg-black/[0.04] hover:text-zinc-900 dark:text-zinc-400 dark:hover:bg-white/[0.05] dark:hover:text-zinc-100',
              )}
            >
              <AppIcon
                icon={ShieldKeyIcon}
                fallback={PhosphorVault}
                size={14}
              />
              <span>Blink Vault</span>
            </button>

            <button
              type="button"
              onClick={() => setShowSettings((v) => !v)}
              className="bencho-tactile flex w-full items-center justify-between rounded-lg px-2 py-1.5 text-left text-[12px] text-zinc-500 hover:bg-black/[0.04] hover:text-zinc-800 dark:text-zinc-400 dark:hover:bg-white/[0.05] dark:hover:text-zinc-200 cursor-pointer"
            >
              <span className="flex items-center gap-2">
                <AppIcon icon={Settings02Icon} size={13} />
                <span>Connection</span>
              </span>
              <span
                className={cn(
                  'h-1.5 w-1.5 rounded-full',
                  token ? 'bg-emerald-500' : 'bg-amber-400',
                )}
              />
            </button>

            {showSettings && (
              <div className="ripple-card rounded-xl p-2.5 space-y-2.5">
                {/* Appearance Switcher */}
                <div className="space-y-1">
                  <div className="text-[10px] font-medium text-zinc-400 dark:text-zinc-500">
                    Appearance
                  </div>
                  <div className="grid grid-cols-3 gap-1 rounded-lg border border-black/[0.06] bg-zinc-100/80 p-0.5 dark:border-white/[0.07] dark:bg-[#14161a]">
                    {(
                      [
                        { id: 'light', label: 'Light', icon: Sun01Icon },
                        { id: 'dark', label: 'Dark', icon: Moon02Icon },
                        { id: 'system', label: 'Auto', icon: ComputerIcon },
                      ] as const
                    ).map((opt) => (
                      <button
                        key={opt.id}
                        type="button"
                        onClick={() => setTheme(opt.id as ThemePreference)}
                        className={cn(
                          'bencho-tactile flex items-center justify-center gap-1 rounded-md py-1 text-[10.5px] font-medium cursor-pointer',
                          theme === opt.id
                            ? 'bg-white text-zinc-900 border border-black/[0.06] dark:bg-[#242830] dark:text-zinc-100 dark:border-white/[0.08]'
                            : 'text-zinc-500 hover:text-zinc-800 dark:text-zinc-400 dark:hover:text-zinc-200',
                        )}
                      >
                        <AppIcon icon={opt.icon} size={11} />
                        <span>{opt.label}</span>
                      </button>
                    ))}
                  </div>
                </div>

                {/* Agents */}
                <div className="space-y-1 border-t border-black/[0.06] dark:border-white/[0.07] pt-2">
                  <div className="text-[10px] font-medium text-zinc-400 dark:text-zinc-500">
                    Agents
                  </div>
                  {PROVIDERS.map((p) => {
                    const selected = provider === p.id;
                    const auth = authStatuses.find((s) => s.provider === p.id);
                    return (
                      <button
                        key={p.id}
                        type="button"
                        onClick={() => setProvider(p.id)}
                        className={cn(
                          'flex w-full items-center justify-between rounded-lg px-2 py-1 text-left text-[11.5px] cursor-pointer',
                          selected
                            ? 'bg-zinc-100 font-medium text-zinc-900 dark:bg-white/[0.08] dark:text-zinc-100'
                            : 'text-zinc-600 hover:bg-zinc-50 dark:text-zinc-400 dark:hover:bg-white/[0.04] dark:hover:text-zinc-200',
                        )}
                      >
                        <span className="flex items-center gap-1.5">
                          <ProviderBrandIcon provider={p.id} size={13} />
                          <span>{p.label}</span>
                        </span>
                        {auth?.authenticated && (
                          <AppIcon
                            icon={CheckmarkCircle02Icon}
                            size={11}
                            className="text-emerald-600 dark:text-emerald-400"
                          />
                        )}
                      </button>
                    );
                  })}
                </div>

                {/* RPC Token */}
                <div className="space-y-1 border-t border-black/[0.06] dark:border-white/[0.07] pt-2">
                  <div className="text-[10px] font-medium text-zinc-400 dark:text-zinc-500">
                    RPC Token
                  </div>
                  <div className="relative">
                    <Input
                      type={showToken ? 'text' : 'password'}
                      className="h-7 pr-7 font-mono text-[10px]"
                      placeholder="Paste bearer token"
                      value={token}
                      onChange={(e) => setToken(e.currentTarget.value)}
                    />
                    <button
                      type="button"
                      onClick={() => setShowToken((v) => !v)}
                      className="absolute right-2 top-1/2 -translate-y-1/2 text-zinc-400 hover:text-zinc-700 dark:text-zinc-500 dark:hover:text-zinc-200 cursor-pointer"
                    >
                      <AppIcon
                        icon={showToken ? ViewOffIcon : ViewIcon}
                        size={12}
                      />
                    </button>
                  </div>
                </div>
              </div>
            )}
          </div>
        </aside>
      )}

      {/* Main Content */}
      <main className="relative flex h-screen flex-col overflow-hidden bg-white dark:bg-[#16181c]">
        {/* Top Bar */}
        {activeView === 'vault' ? (
          <header className="flex h-11 shrink-0 items-center justify-between px-4">
            <div className="flex items-center gap-2">
              {!sidebarOpen && (
                <Button
                  variant="ghost"
                  size="icon"
                  onClick={() => setSidebarOpen(true)}
                  title="Open chat sidebar"
                >
                  <AppIcon icon={LayoutLeftIcon} size={15} />
                </Button>
              )}
              <span className="text-xs font-medium text-zinc-700 dark:text-zinc-200">
                Blink Vault
              </span>
            </div>
          </header>
        ) : showEmptyHero ? null : (
          <header className="pointer-events-none absolute inset-x-0 top-0 z-50 flex h-14 items-center justify-between bg-gradient-to-b from-white via-white/85 to-transparent px-4 dark:from-[#16181c] dark:via-[#16181c]/85 dark:to-transparent">
            <div className="pointer-events-auto flex items-center gap-2">
              {!sidebarOpen && (
                <Button
                  variant="ghost"
                  size="icon"
                  onClick={() => setSidebarOpen(true)}
                  title="Open chat sidebar"
                >
                  <AppIcon icon={LayoutLeftIcon} size={15} />
                </Button>
              )}
            </div>

            {activeThread && (
              <div
                ref={chatMenuRef}
                className="pointer-events-auto absolute left-1/2 top-1/2 -translate-x-1/2 -translate-y-1/2"
              >
                <div className="ripple-chat-pill flex h-9 items-center gap-1.5 rounded-full border border-black/[0.09] bg-white py-1 pl-1 pr-1.5 text-zinc-800 dark:border-white/[0.10] dark:bg-[#1c1f25] dark:text-zinc-100">
                  <span className="grid h-7 w-7 shrink-0 place-items-center rounded-full bg-zinc-100 text-zinc-600 dark:bg-white/[0.08] dark:text-zinc-300">
                    <AppIcon icon={Message01Icon} size={13} />
                  </span>
                  {isEditingTitle ? (
                    <input
                      type="text"
                      autoFocus
                      value={draftTitle}
                      onChange={(e) => setDraftTitle(e.currentTarget.value)}
                      onBlur={() => {
                        const trimmed = draftTitle.trim();
                        if (trimmed && trimmed !== activeThread.title) {
                          setThreads((prev) =>
                            prev.map((t) =>
                              t.threadId === activeThread.threadId
                                ? { ...t, title: trimmed }
                                : t,
                            ),
                          );
                        }
                        setIsEditingTitle(false);
                      }}
                      onKeyDown={(e) => {
                        if (e.key === 'Enter') {
                          e.currentTarget.blur();
                        } else if (e.key === 'Escape') {
                          setIsEditingTitle(false);
                        }
                      }}
                      className="w-36 bg-transparent px-1 text-[12px] font-medium text-zinc-900 focus:outline-none dark:text-zinc-100"
                    />
                  ) : (
                    <button
                      type="button"
                      onClick={() => {
                        setDraftTitle(activeThread.title);
                        setIsEditingTitle(true);
                      }}
                      title="Click to rename chat"
                      className="ripple-chat-pill-title max-w-40 truncate pr-1 text-[12px] font-medium hover:text-zinc-950 dark:hover:text-white cursor-text"
                    >
                      {activeThread.title}
                    </button>
                  )}
                  <div className="relative">
                    <button
                      type="button"
                      onClick={(e) => {
                        e.stopPropagation();
                        setShowMoveToSubmenu(false);
                        setShowChatMenu((value) => !value);
                      }}
                      className="grid h-7 w-7 shrink-0 place-items-center rounded-full text-zinc-400 hover:bg-zinc-100 hover:text-zinc-800 dark:text-zinc-500 dark:hover:bg-white/[0.07] dark:hover:text-zinc-200 cursor-pointer"
                      title="Chat settings"
                      aria-expanded={showChatMenu}
                    >
                      <AppIcon icon={MoreHorizontalIcon} size={14} />
                    </button>

                    {showChatMenu && (
                      <div className="ripple-card ripple-popover absolute left-1/2 top-[calc(100%+10px)] z-50 w-36 -translate-x-1/2 rounded-xl p-1.5 text-[11.5px]">
                    <button
                      type="button"
                      onMouseEnter={() => {
                        if (moveToTimerRef.current) {
                          window.clearTimeout(moveToTimerRef.current);
                          moveToTimerRef.current = null;
                        }
                        setShowMoveToSubmenu(false);
                      }}
                      onClick={() => {
                        setDraftTitle(activeThread.title);
                        setIsEditingTitle(true);
                        setShowChatMenu(false);
                      }}
                      className="flex w-full items-center gap-2 rounded-lg px-2 py-1.5 text-left text-zinc-700 hover:bg-zinc-100 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
                    >
                      <AppIcon icon={Edit02Icon} size={12} />
                      <span>Rename</span>
                    </button>
                    <button
                      type="button"
                      onMouseEnter={() => {
                        if (moveToTimerRef.current) {
                          window.clearTimeout(moveToTimerRef.current);
                          moveToTimerRef.current = null;
                        }
                        setShowMoveToSubmenu(false);
                      }}
                      onClick={() => {
                        togglePinThread(activeThread.threadId);
                        setShowChatMenu(false);
                      }}
                      className="flex w-full items-center gap-2 rounded-lg px-2 py-1.5 text-left text-zinc-700 hover:bg-zinc-100 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
                    >
                      <AppIcon icon={PinIcon} size={12} />
                      <span>{pinnedIds.includes(activeThread.threadId) ? 'Unpin chat' : 'Pin chat'}</span>
                    </button>
                    <div
                      className="relative"
                      onMouseEnter={() => {
                        if (moveToTimerRef.current) {
                          window.clearTimeout(moveToTimerRef.current);
                          moveToTimerRef.current = null;
                        }
                        setShowMoveToSubmenu(true);
                      }}
                      onMouseLeave={() => {
                        moveToTimerRef.current = window.setTimeout(() => {
                          setShowMoveToSubmenu(false);
                        }, 150);
                      }}
                    >
                      <button
                        type="button"
                        onClick={() => setShowMoveToSubmenu((v) => !v)}
                        className="flex w-full items-center justify-between rounded-lg px-2 py-1.5 text-left text-zinc-700 hover:bg-zinc-100 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
                      >
                        <span className="flex items-center gap-2">
                          <AppIcon icon={Folder01Icon} size={12} />
                          <span>Move to</span>
                        </span>
                        <span className="text-zinc-400 dark:text-zinc-500">›</span>
                      </button>

                      {showMoveToSubmenu && (
                        <div className="absolute left-full top-0 pl-2 z-50">
                          <div className="ripple-card ripple-popover w-40 rounded-xl p-1.5 text-[11.5px]">
                          {Boolean(threadFolders[activeThread.threadId]) && (
                            <button
                              type="button"
                              onClick={() => {
                                setThreadFolders((prev) => {
                                  const next = { ...prev };
                                  delete next[activeThread.threadId];
                                  localStorage.setItem(
                                    'ripple_thread_folders',
                                    JSON.stringify(next),
                                  );
                                  return next;
                                });
                                setShowMoveToSubmenu(false);
                                setShowChatMenu(false);
                              }}
                              className="flex w-full items-center gap-2 rounded-lg px-2 py-1.5 text-left text-zinc-700 hover:bg-zinc-100 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer"
                            >
                              <AppIcon icon={Message01Icon} size={12} />
                              <span>Chats</span>
                            </button>
                          )}
                          {allFolderNames
                            .filter((fn) => fn !== 'Chats')
                            .map((fn) => {
                              const isCurrent =
                                threadFolders[activeThread.threadId] === fn;
                              return (
                                <button
                                  key={fn}
                                  type="button"
                                  onClick={() => {
                                    setThreadFolders((prev) => {
                                      const next = {
                                        ...prev,
                                        [activeThread.threadId]: fn,
                                      };
                                      localStorage.setItem(
                                        'ripple_thread_folders',
                                        JSON.stringify(next),
                                      );
                                      return next;
                                    });
                                    setShowMoveToSubmenu(false);
                                    setShowChatMenu(false);
                                  }}
                                  className={cn(
                                    'flex w-full items-center justify-between gap-2 rounded-lg px-2 py-1.5 text-left text-zinc-700 hover:bg-zinc-100 dark:text-zinc-300 dark:hover:bg-white/[0.06] cursor-pointer',
                                    isCurrent && 'bg-zinc-100/80 dark:bg-white/[0.07]',
                                  )}
                                >
                                  <span className="flex min-w-0 items-center gap-2">
                                    <AppIcon icon={Folder01Icon} size={12} />
                                    <span className="truncate">{fn}</span>
                                  </span>
                                  {isCurrent && (
                                    <AppIcon icon={Tick02Icon} size={12} />
                                  )}
                                </button>
                              );
                            })}
                          </div>
                        </div>
                      )}
                    </div>
                  </div>
                    )}
                  </div>
                </div>
              </div>
            )}
          </header>
        )}

        {activeView === 'vault' ? (
          <VaultPanel rpcUrl={RPC_URL} token={token} />
        ) : showEmptyHero ? (
          /* Spacious Empty Hero */
          <div className="flex flex-1 flex-col items-center justify-center overflow-y-auto px-6 pb-[14vh]">
            <div className="w-full max-w-[640px]">
              <div className="mb-3 flex justify-center">
                <div className="inline-flex items-center gap-1 rounded-xl border border-black/[0.06] bg-zinc-100/80 p-0.5 dark:border-white/[0.07] dark:bg-[#14161a]">
                  <button
                    type="button"
                    onClick={() => setHeroMode('agent')}
                    className={cn(
                      'bencho-tactile flex items-center gap-1.5 rounded-lg px-2.5 py-1 text-xs font-medium cursor-pointer',
                      heroMode === 'agent'
                        ? 'border border-black/[0.06] bg-white text-zinc-900 dark:border-white/[0.08] dark:bg-[#242830] dark:text-zinc-100'
                        : 'border border-transparent text-zinc-500 hover:text-zinc-800 dark:text-zinc-400 dark:hover:text-zinc-200',
                    )}
                  >
                    <span>AI Agents</span>
                    <kbd className="inline-flex h-4 min-w-[16px] items-center justify-center rounded border border-b-2 border-black/[0.14] bg-zinc-50 px-1 font-mono text-[10px] font-medium leading-none text-zinc-500 dark:border-white/[0.14] dark:bg-white/[0.06] dark:text-zinc-400">
                      A
                    </kbd>
                  </button>
                  <button
                    type="button"
                    onClick={() => setHeroMode('search')}
                    className={cn(
                      'bencho-tactile flex items-center gap-1.5 rounded-lg px-2.5 py-1 text-xs font-medium cursor-pointer',
                      heroMode === 'search'
                        ? 'border border-black/[0.06] bg-white text-zinc-900 dark:border-white/[0.08] dark:bg-[#242830] dark:text-zinc-100'
                        : 'border border-transparent text-zinc-500 hover:text-zinc-800 dark:text-zinc-400 dark:hover:text-zinc-200',
                    )}
                  >
                    <span>Search</span>
                    <kbd className="inline-flex h-4 min-w-[16px] items-center justify-center rounded border border-b-2 border-black/[0.14] bg-zinc-50 px-1 font-mono text-[10px] font-medium leading-none text-zinc-500 dark:border-white/[0.14] dark:bg-white/[0.06] dark:text-zinc-400">
                      S
                    </kbd>
                  </button>
                </div>
              </div>
              {renderComposer()}
            </div>
          </div>
        ) : (
          /* Active Conversation Stream */
          <>
            <div className="flex-1 overflow-y-auto px-6 pt-24 pb-8">
              <div className="mx-auto flex max-w-[720px] flex-col gap-3">
                {events.map((evt) => {
                  if (evt.type === 'turn.start') {
                    return (
                      <div
                        key={evt.id}
                        className="ml-auto max-w-[80%] rounded-2xl bg-zinc-100 px-4 py-2.5 dark:bg-white/[0.07]"
                      >
                        {evt.checkpointId && (
                          <div className="mb-1 flex justify-end">
                            <Button
                              variant="ghost"
                              size="xs"
                              onClick={() => handleRollback(evt.checkpointId!)}
                            >
                              <AppIcon icon={RotateLeft01Icon} size={12} />
                              <span>Rollback</span>
                            </Button>
                          </div>
                        )}
                        <p className="m-0 whitespace-pre-wrap break-words [overflow-wrap:anywhere] text-[13px] leading-relaxed text-zinc-800 dark:text-zinc-200">
                          {evt.prompt}
                        </p>
                      </div>
                    );
                  }

                  if (evt.type === 'tool.approval_required') {
                    const decision = evt.approvalId
                      ? resolvedApprovals[evt.approvalId]
                      : undefined;
                    return (
                      <div
                        key={evt.id}
                        className="ripple-card rounded-2xl border-amber-200 bg-amber-50/40 dark:border-amber-500/25 dark:bg-amber-500/10 p-3.5"
                      >
                        <div className="mb-1.5 flex items-center justify-between">
                          <Badge variant="warning">
                            <AppIcon icon={Alert02Icon} size={11} />
                            Ask first · Tier {evt.riskTier}
                          </Badge>
                          {decision && (
                            <Badge
                              variant={
                                decision === 'approved'
                                  ? 'success'
                                  : 'destructive'
                              }
                            >
                              {decision}
                            </Badge>
                          )}
                        </div>
                        <p className="m-0 text-xs text-zinc-700 dark:text-zinc-300">
                          <code className="rounded bg-white px-1 py-0.5 text-zinc-900 dark:bg-white/[0.08] dark:text-zinc-100">
                            {evt.action}
                          </code>{' '}
                          — {evt.reason}
                        </p>
                        {!decision && (
                          <div className="mt-2.5 flex items-center gap-2">
                            <Button
                              variant="success"
                              size="sm"
                              onClick={() =>
                                handleApproval(evt.approvalId!, true)
                              }
                            >
                              Approve
                            </Button>
                            <Button
                              variant="destructive"
                              size="sm"
                              onClick={() =>
                                handleApproval(evt.approvalId!, false)
                              }
                            >
                              Deny
                            </Button>
                          </div>
                        )}
                      </div>
                    );
                  }

                  if (evt.type === 'browser.signal') {
                    return (
                      <Badge
                        key={evt.id}
                        variant="warning"
                        className="self-start"
                      >
                        <AppIcon icon={Alert02Icon} size={11} />
                        <span>
                          [{evt.signal?.type}] {evt.signal?.detail}
                        </span>
                      </Badge>
                    );
                  }

                  if (evt.type === 'tool.call') {
                    return (
                      <Badge
                        key={evt.id}
                        variant="default"
                        className="self-start"
                      >
                        <AppIcon icon={CommandLineIcon} size={11} />
                        <span className="font-mono">{evt.toolName}</span>
                      </Badge>
                    );
                  }

                  if (evt.type === 'turn.completed') {
                    if (!evt.error && !evt.diffSummary) return null;
                    return (
                      <div
                        key={evt.id}
                        className="rounded-xl border border-black/[0.06] bg-zinc-50 px-3 py-2 text-[11px] text-zinc-500 dark:border-white/[0.07] dark:bg-white/[0.03] dark:text-zinc-400"
                      >
                        {evt.error ? (
                          <span className="text-red-600 dark:text-red-400">
                            Error: {evt.error}
                          </span>
                        ) : (
                          <span>
                            Turn completed · {evt.diffSummary}
                          </span>
                        )}
                      </div>
                    );
                  }

                  return (
                    <div
                      key={evt.id}
                      className={cn(
                        'whitespace-pre-wrap break-words [overflow-wrap:anywhere] text-[13px] leading-relaxed',
                        evt.type === 'thinking'
                          ? 'text-zinc-400 dark:text-zinc-500 italic'
                          : 'text-zinc-800 dark:text-zinc-200',
                      )}
                    >
                      {evt.delta ?? evt.output}
                    </div>
                  );
                })}
                <div ref={messagesEndRef} />
              </div>
            </div>

            <div className="relative z-20 -mt-6 bg-gradient-to-t from-white via-white/85 to-transparent px-6 pb-4 pt-6 dark:from-[#16181c] dark:via-[#16181c]/85 dark:to-transparent">
              <div className="mx-auto max-w-[720px]">{renderComposer()}</div>
            </div>
          </>
        )}
      </main>
    </div>
  );
}
