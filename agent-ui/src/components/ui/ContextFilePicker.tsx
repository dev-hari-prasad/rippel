import {
  BrowserIcon,
  File02Icon,
  Folder01Icon,
  Globe02Icon,
  MoreHorizontalIcon,
  Tick02Icon,
} from '@hugeicons/core-free-icons';
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { cn } from '../../lib/utils';
import { AppIcon } from './Icon';

export interface OpenTabInfo {
  id: string;
  title: string;
  url: string;
  domain: string;
  favIconUrl?: string;
  groupId?: number;
  groupTitle?: string;
  active?: boolean;
}

export interface TabGroupInfo {
  id: number;
  title: string;
  color?: string;
}

export interface ContextAttachment {
  id: string;
  kind: 'tab' | 'file';
  label: string;
  detail: string;
}

interface ContextFilePickerProps {
  openTabs: OpenTabInfo[];
  tabGroups: TabGroupInfo[];
  attachments: ContextAttachment[];
  onToggleTab: (tab: OpenTabInfo) => void;
  onAttachTabs: (tabs: OpenTabInfo[]) => void;
  onUploadFile: () => void;
  onClose: () => void;
}

type PickerAction =
  | { key: string; run: () => void }
  | { key: string; run: () => void };

function TabFavicon({
  favIconUrl,
  isHighlighted,
}: {
  favIconUrl?: string;
  isHighlighted?: boolean;
}) {
  const [failed, setFailed] = useState(false);
  if (favIconUrl && !failed) {
    return (
      <img
        src={favIconUrl}
        alt=""
        className="h-3.5 w-3.5 shrink-0 rounded-[3px] object-contain"
        onError={() => setFailed(true)}
      />
    );
  }
  return (
    <AppIcon
      icon={Globe02Icon}
      size={14}
      className={cn(
        'shrink-0',
        isHighlighted
          ? 'text-white/90'
          : 'text-zinc-500 dark:text-zinc-400',
      )}
    />
  );
}

export function ContextFilePicker({
  openTabs,
  tabGroups,
  attachments,
  onToggleTab,
  onAttachTabs,
  onUploadFile,
  onClose,
}: ContextFilePickerProps) {
  const [query, setQuery] = useState('');
  const [showAllTabs, setShowAllTabs] = useState(false);
  const [activeIndex, setActiveIndex] = useState<number>(-1);
  const searchInputRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    searchInputRef.current?.focus();
  }, []);

  const q = query.trim().toLowerCase();

  const attachedIds = useMemo(
    () => new Set(attachments.map((a) => a.id)),
    [attachments],
  );

  // Build groups list with their tabs
  const groupsWithTabs = useMemo(() => {
    return tabGroups
      .map((g) => ({
        ...g,
        tabs: openTabs.filter((t) => t.groupId === g.id),
      }))
      .filter(
        (g) =>
          g.tabs.length > 0 &&
          (!q || g.title.toLowerCase().includes(q)),
      );
  }, [tabGroups, openTabs, q]);

  // Filter tabs by search query
  const filteredTabs = useMemo(() => {
    if (!q) return openTabs;
    return openTabs.filter(
      (t) =>
        t.title.toLowerCase().includes(q) ||
        t.domain.toLowerCase().includes(q) ||
        t.url.toLowerCase().includes(q),
    );
  }, [openTabs, q]);

  const visibleTabs = useMemo(() => {
    if (showAllTabs || q) return filteredTabs;
    return filteredTabs.slice(0, 5);
  }, [filteredTabs, showAllTabs, q]);

  const hasMoreTabs = !showAllTabs && !q && filteredTabs.length > 5;

  // Group open tabs by domain
  const domainGroups = useMemo(() => {
    const map = new Map<
      string,
      { domain: string; tabs: OpenTabInfo[]; favIconUrl?: string }
    >();
    for (const tab of openTabs) {
      const domain = tab.domain || 'other';
      const existing = map.get(domain);
      if (existing) {
        existing.tabs.push(tab);
        if (!existing.favIconUrl && tab.favIconUrl) {
          existing.favIconUrl = tab.favIconUrl;
        }
      } else {
        map.set(domain, {
          domain,
          tabs: [tab],
          favIconUrl: tab.favIconUrl,
        });
      }
    }
    return Array.from(map.values())
      .filter((d) => !q || d.domain.toLowerCase().includes(q))
      .sort((a, b) => b.tabs.length - a.tabs.length)
      .slice(0, 6);
  }, [openTabs, q]);

  const showAllOpenRow =
    openTabs.length > 0 && (!q || 'all open tabs'.includes(q));

  // Build flat action list for keyboard navigation
  const actions: PickerAction[] = useMemo(() => {
    const list: PickerAction[] = [];
    for (const g of groupsWithTabs) {
      list.push({
        key: `group-${g.id}`,
        run: () => onAttachTabs(g.tabs),
      });
    }
    for (const t of visibleTabs) {
      list.push({
        key: `tab-${t.id}`,
        run: () => onToggleTab(t),
      });
    }
    if (hasMoreTabs) {
      list.push({
        key: 'view-more-tabs',
        run: () => setShowAllTabs(true),
      });
    }
    if (showAllOpenRow) {
      list.push({
        key: 'all-open-tabs',
        run: () => onAttachTabs(openTabs),
      });
    }
    for (const dg of domainGroups) {
      list.push({
        key: `domain-${dg.domain}`,
        run: () => onAttachTabs(dg.tabs),
      });
    }
    list.push({
      key: 'upload-file',
      run: onUploadFile,
    });
    return list;
  }, [
    groupsWithTabs,
    visibleTabs,
    hasMoreTabs,
    showAllOpenRow,
    openTabs,
    domainGroups,
    onAttachTabs,
    onToggleTab,
    onUploadFile,
  ]);

  // Default highlight to "Upload file from computer" when not searching,
  // or first item when searching.
  useEffect(() => {
    if (q && actions.length > 0) {
      setActiveIndex(0);
    } else if (!q) {
      setActiveIndex(actions.length - 1);
    }
  }, [q, actions.length]);

  const actionIndexMap = useMemo(() => {
    const map = new Map<string, number>();
    actions.forEach((a, idx) => map.set(a.key, idx));
    return map;
  }, [actions]);

  function handleKeyDown(e: KeyboardEvent) {
    if (e.key === 'Escape') {
      e.preventDefault();
      onClose();
      return;
    }
    if (actions.length === 0) return;
    if (e.key === 'ArrowDown') {
      e.preventDefault();
      setActiveIndex((prev) => (prev + 1) % actions.length);
    } else if (e.key === 'ArrowUp') {
      e.preventDefault();
      setActiveIndex((prev) => (prev - 1 + actions.length) % actions.length);
    } else if (e.key === 'Enter') {
      e.preventDefault();
      const target = actions[activeIndex] ?? actions[actions.length - 1];
      target?.run();
    }
  }

  return (
    <div
      className="w-[320px] overflow-hidden rounded-2xl border border-black/[0.09] bg-white text-zinc-900 dark:border-white/[0.12] dark:bg-[#1e1e20] dark:text-zinc-100"
      onKeyDown={handleKeyDown}
    >
      {/* Top search bar */}
      <div className="p-2 pb-1.5">
        <input
          ref={searchInputRef}
          type="text"
          value={query}
          onInput={(e) => setQuery(e.currentTarget.value)}
          placeholder="Search tabs, history, bookmarks"
          className="w-full rounded-lg border border-black/[0.07] bg-zinc-100/80 px-2.5 py-1.5 text-[12.5px] text-zinc-900 placeholder:text-zinc-400 focus:border-black/[0.18] focus:outline-none dark:border-white/[0.08] dark:bg-white/[0.06] dark:text-zinc-100 dark:placeholder:text-zinc-500 dark:focus:border-white/[0.22]"
        />
      </div>

      {/* Scrollable sections */}
      <div className="max-h-[340px] overflow-y-auto px-1.5 pb-1.5 space-y-1">
        {/* GROUPS */}
        {groupsWithTabs.length > 0 && (
          <div className="pt-1">
            <div className="px-2 pb-1 text-[10px] font-semibold tracking-wider text-zinc-400 uppercase dark:text-zinc-500">
              Groups
            </div>
            <div className="space-y-0.5">
              {groupsWithTabs.map((group) => {
                const idx = actionIndexMap.get(`group-${group.id}`) ?? -1;
                const active = idx === activeIndex;
                return (
                  <button
                    key={group.id}
                    type="button"
                    onMouseEnter={() => setActiveIndex(idx)}
                    onClick={() => onAttachTabs(group.tabs)}
                    className={cn(
                      'flex w-full items-center justify-between gap-2 rounded-lg px-2 py-1.5 text-left text-[12.5px] cursor-pointer',
                      active
                        ? 'bg-[#1d6ef5] text-white'
                        : 'text-zinc-800 hover:bg-zinc-100 dark:text-zinc-200 dark:hover:bg-white/[0.07]',
                    )}
                  >
                    <span className="flex min-w-0 items-center gap-2">
                      <AppIcon
                        icon={Folder01Icon}
                        size={14}
                        className={cn(
                          'shrink-0',
                          active
                            ? 'text-white/90'
                            : 'text-zinc-500 dark:text-zinc-400',
                        )}
                      />
                      <span className="truncate font-medium">{group.title}</span>
                    </span>
                    <span
                      className={cn(
                        'shrink-0 text-[11px]',
                        active
                          ? 'text-white/75'
                          : 'text-zinc-400 dark:text-zinc-500',
                      )}
                    >
                      ({group.tabs.length})
                    </span>
                  </button>
                );
              })}
            </div>
            <div className="mx-1.5 mt-1.5 border-t border-black/[0.06] dark:border-white/[0.08]" />
          </div>
        )}

        {/* TABS */}
        <div className="pt-1">
          <div className="px-2 pb-1 text-[10px] font-semibold tracking-wider text-zinc-400 uppercase dark:text-zinc-500">
            Tabs
          </div>
          <div className="space-y-0.5">
            {visibleTabs.map((tab) => {
              const idx = actionIndexMap.get(`tab-${tab.id}`) ?? -1;
              const active = idx === activeIndex;
              const attached = attachedIds.has(tab.id);
              return (
                <button
                  key={tab.id}
                  type="button"
                  onMouseEnter={() => setActiveIndex(idx)}
                  onClick={() => onToggleTab(tab)}
                  className={cn(
                    'flex w-full items-center justify-between gap-2 rounded-lg px-2 py-1.5 text-left text-[12.5px] cursor-pointer',
                    active
                      ? 'bg-[#1d6ef5] text-white'
                      : 'text-zinc-800 hover:bg-zinc-100 dark:text-zinc-200 dark:hover:bg-white/[0.07]',
                  )}
                >
                  <span className="flex min-w-0 items-center gap-2">
                    <TabFavicon
                      favIconUrl={tab.favIconUrl}
                      isHighlighted={active}
                    />
                    <span className="truncate font-medium">{tab.title}</span>
                  </span>
                  {attached && (
                    <AppIcon
                      icon={Tick02Icon}
                      size={13}
                      className={cn(
                        'shrink-0',
                        active ? 'text-white' : 'text-zinc-500 dark:text-zinc-300',
                      )}
                    />
                  )}
                </button>
              );
            })}

            {visibleTabs.length === 0 && (
              <div className="px-2 py-2 text-[11.5px] text-zinc-400 dark:text-zinc-500">
                No matching open tabs
              </div>
            )}

            {hasMoreTabs && (
              <button
                type="button"
                onMouseEnter={() =>
                  setActiveIndex(actionIndexMap.get('view-more-tabs') ?? -1)
                }
                onClick={() => setShowAllTabs(true)}
                className={cn(
                  'flex w-full items-center justify-between gap-2 rounded-lg px-2 py-1.5 text-left text-[12.5px] cursor-pointer',
                  activeIndex === actionIndexMap.get('view-more-tabs')
                    ? 'bg-[#1d6ef5] text-white'
                    : 'text-zinc-600 hover:bg-zinc-100 dark:text-zinc-300 dark:hover:bg-white/[0.07]',
                )}
              >
                <span className="flex items-center gap-2">
                  <AppIcon icon={MoreHorizontalIcon} size={14} />
                  <span>View more</span>
                </span>
                <span className="text-xs opacity-60">›</span>
              </button>
            )}
          </div>
        </div>

        {/* DOMAIN-GROUPED OPEN TABS */}
        {(showAllOpenRow || domainGroups.length > 0) && (
          <div className="pt-0.5">
            <div className="mx-1.5 mb-1.5 border-t border-black/[0.06] dark:border-white/[0.08]" />
            <div className="space-y-0.5">
              {showAllOpenRow && (
                <button
                  type="button"
                  onMouseEnter={() =>
                    setActiveIndex(actionIndexMap.get('all-open-tabs') ?? -1)
                  }
                  onClick={() => onAttachTabs(openTabs)}
                  className={cn(
                    'flex w-full items-center gap-2 rounded-lg px-2 py-1.5 text-left text-[12.5px] cursor-pointer',
                    activeIndex === actionIndexMap.get('all-open-tabs')
                      ? 'bg-[#1d6ef5] text-white'
                      : 'text-zinc-800 hover:bg-zinc-100 dark:text-zinc-200 dark:hover:bg-white/[0.07]',
                  )}
                >
                  <AppIcon
                    icon={BrowserIcon}
                    size={14}
                    className={cn(
                      'shrink-0',
                      activeIndex === actionIndexMap.get('all-open-tabs')
                        ? 'text-white/90'
                        : 'text-zinc-500 dark:text-zinc-400',
                    )}
                  />
                  <span className="truncate font-medium">
                    All open tabs{' '}
                    <span
                      className={cn(
                        'font-normal',
                        activeIndex === actionIndexMap.get('all-open-tabs')
                          ? 'text-white/75'
                          : 'text-zinc-400 dark:text-zinc-500',
                      )}
                    >
                      ({openTabs.length})
                    </span>
                  </span>
                </button>
              )}

              {domainGroups.map((dg) => {
                const idx = actionIndexMap.get(`domain-${dg.domain}`) ?? -1;
                const active = idx === activeIndex;
                return (
                  <button
                    key={dg.domain}
                    type="button"
                    onMouseEnter={() => setActiveIndex(idx)}
                    onClick={() => onAttachTabs(dg.tabs)}
                    className={cn(
                      'flex w-full items-center gap-2 rounded-lg px-2 py-1.5 text-left text-[12.5px] cursor-pointer',
                      active
                        ? 'bg-[#1d6ef5] text-white'
                        : 'text-zinc-800 hover:bg-zinc-100 dark:text-zinc-200 dark:hover:bg-white/[0.07]',
                    )}
                  >
                    <TabFavicon
                      favIconUrl={dg.favIconUrl}
                      isHighlighted={active}
                    />
                    <span className="truncate font-medium">
                      All open {dg.domain} tabs{' '}
                      <span
                        className={cn(
                          'font-normal',
                          active
                            ? 'text-white/75'
                            : 'text-zinc-400 dark:text-zinc-500',
                        )}
                      >
                        ({dg.tabs.length})
                      </span>
                    </span>
                  </button>
                );
              })}
            </div>
          </div>
        )}

        {/* FILES */}
        <div className="pt-0.5">
          <div className="mx-1.5 mb-1.5 border-t border-black/[0.06] dark:border-white/[0.08]" />
          <div className="px-2 pb-1 text-[10px] font-semibold tracking-wider text-zinc-400 uppercase dark:text-zinc-500">
            Files
          </div>
          <button
            type="button"
            onMouseEnter={() =>
              setActiveIndex(actionIndexMap.get('upload-file') ?? -1)
            }
            onClick={onUploadFile}
            className={cn(
              'flex w-full items-center gap-2 rounded-lg px-2 py-1.5 text-left text-[12.5px] font-medium cursor-pointer',
              activeIndex === actionIndexMap.get('upload-file')
                ? 'bg-[#1d6ef5] text-white'
                : 'text-zinc-800 hover:bg-zinc-100 dark:text-zinc-200 dark:hover:bg-white/[0.07]',
            )}
          >
            <AppIcon
              icon={File02Icon}
              size={14}
              className={cn(
                'shrink-0',
                activeIndex === actionIndexMap.get('upload-file')
                  ? 'text-white'
                  : 'text-zinc-500 dark:text-zinc-400',
              )}
            />
            <span>Upload file from computer</span>
          </button>
        </div>
      </div>
    </div>
  );
}
