import {
  Folder01Icon,
  FolderAddIcon,
  Message01Icon,
  Search01Icon,
  Tick02Icon,
} from '@hugeicons/core-free-icons';
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { cn } from '../../lib/utils';
import { AppIcon } from './Icon';

interface FolderDropdownProps {
  folders: string[];
  selectedFolder: string;
  onSelectFolder: (folder: string) => void;
  onCreateFolder: (folder: string) => void;
  placement?: 'top' | 'bottom';
}

/**
 * Searchable Bencho-style folder selector dropdown matching ModelDropdown
 * (light/dark, zero box-shadow, outside-click & Escape dismissal).
 */
export function FolderDropdown({
  folders,
  selectedFolder,
  onSelectFolder,
  onCreateFolder,
  placement = 'bottom',
}: FolderDropdownProps) {
  const [open, setOpen] = useState(false);
  const [search, setSearch] = useState('');
  const [creating, setCreating] = useState(false);
  const [newSpaceName, setNewSpaceName] = useState('');
  const containerRef = useRef<HTMLDivElement>(null);

  useEffect(() => {
    if (!open) {
      setCreating(false);
      setNewSpaceName('');
      return;
    }
    const onPointerDown = (e: PointerEvent) => {
      if (
        containerRef.current &&
        !containerRef.current.contains(e.target as Node)
      ) {
        setOpen(false);
      }
    };
    const onKeyDown = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setOpen(false);
    };
    document.addEventListener('pointerdown', onPointerDown);
    document.addEventListener('keydown', onKeyDown);
    return () => {
      document.removeEventListener('pointerdown', onPointerDown);
      document.removeEventListener('keydown', onKeyDown);
    };
  }, [open]);

  const filtered = useMemo(() => {
    const q = search.trim().toLowerCase();
    return folders.filter((f) => !q || f.toLowerCase().includes(q));
  }, [folders, search]);

  const trimmedSearch = search.trim();
  const canCreate =
    trimmedSearch.length > 0 &&
    !folders.some((f) => f.toLowerCase() === trimmedSearch.toLowerCase());

  const activeFolder = selectedFolder || 'Chats';

  return (
    <div ref={containerRef} className="relative">
      <button
        type="button"
        onClick={() => {
          setSearch('');
          setOpen((v) => !v);
        }}
        className={cn(
          'bencho-tactile inline-flex h-7 w-7 items-center justify-center rounded-lg text-zinc-500 hover:bg-black/[0.045] hover:text-zinc-900 dark:text-zinc-400 dark:hover:bg-white/[0.06] dark:hover:text-zinc-100 cursor-pointer',
          activeFolder !== 'Chats' &&
            'border border-black/[0.08] bg-zinc-50 text-zinc-800 dark:border-white/[0.09] dark:bg-white/[0.05] dark:text-zinc-200',
        )}
        title={`Folder: ${activeFolder}`}
        aria-label={`Folder: ${activeFolder}`}
      >
        <AppIcon icon={Folder01Icon} size={14} />
      </button>

      {open && (
        <div
          className={cn(
            'ripple-card ripple-popover absolute left-0 z-40 w-[250px] overflow-hidden rounded-2xl',
            placement === 'top' ? 'bottom-9' : 'top-9',
          )}
        >
          {/* Search / Create Input */}
          <div className="flex items-center gap-2 border-b border-black/[0.06] dark:border-white/[0.07] px-3 py-2.5">
            <AppIcon
              icon={Search01Icon}
              size={13}
              className="shrink-0 text-zinc-400 dark:text-zinc-500"
            />
            <input
              type="text"
              autoFocus
              className="w-full bg-transparent text-xs text-zinc-900 placeholder:text-zinc-400 dark:text-zinc-100 dark:placeholder:text-zinc-500 focus:outline-none"
              placeholder="Search or create space..."
              value={search}
              onChange={(e) => setSearch(e.currentTarget.value)}
              onKeyDown={(e) => {
                if (e.key === 'Enter' && canCreate) {
                  onCreateFolder(trimmedSearch);
                  onSelectFolder(trimmedSearch);
                  setSearch('');
                  setOpen(false);
                }
              }}
            />
          </div>

          {/* Folder List */}
          <div className="max-h-56 overflow-y-auto p-1.5 space-y-0.5">
            {filtered.map((folder) => {
              const isSelected = folder === selectedFolder;
              return (
                <button
                  key={folder}
                  type="button"
                  onClick={() => {
                    onSelectFolder(folder);
                    setOpen(false);
                  }}
                  className={cn(
                    'bencho-tactile flex w-full items-center justify-between gap-2 rounded-lg px-2.5 py-1.5 text-left text-xs cursor-pointer',
                    isSelected
                      ? 'bg-zinc-100/90 text-zinc-900 dark:bg-white/[0.08] dark:text-zinc-100'
                      : 'text-zinc-700 hover:bg-zinc-50 hover:text-zinc-900 dark:text-zinc-300 dark:hover:bg-white/[0.05] dark:hover:text-zinc-100',
                  )}
                >
                  <span className="flex min-w-0 items-center gap-2">
                    <AppIcon
                      icon={folder === 'Chats' ? Message01Icon : Folder01Icon}
                      size={13}
                      className="shrink-0 text-zinc-500 dark:text-zinc-400"
                    />
                    <span className="truncate font-medium">{folder}</span>
                  </span>

                  {isSelected && (
                    <AppIcon
                      icon={Tick02Icon}
                      size={13}
                      className="shrink-0 text-zinc-700 dark:text-zinc-200"
                    />
                  )}
                </button>
              );
            })}

            {canCreate && (
              <button
                type="button"
                onClick={() => {
                  onCreateFolder(trimmedSearch);
                  onSelectFolder(trimmedSearch);
                  setSearch('');
                  setOpen(false);
                }}
                className="bencho-tactile flex w-full items-center gap-2 rounded-lg px-2.5 py-1.5 text-left text-xs text-zinc-700 hover:bg-zinc-50 dark:text-zinc-300 dark:hover:bg-white/[0.05] cursor-pointer"
              >
                <AppIcon
                  icon={FolderAddIcon}
                  size={13}
                  className="shrink-0 text-zinc-500 dark:text-zinc-400"
                />
                <span className="truncate">
                  Create space <strong className="font-medium">&ldquo;{trimmedSearch}&rdquo;</strong>
                </span>
              </button>
            )}
          </div>

          {/* New Space Footer */}
          <div className="border-t border-black/[0.06] bg-zinc-50/60 dark:border-white/[0.07] dark:bg-white/[0.02] px-3 py-2">
            {creating ? (
              <div className="flex items-center gap-1.5">
                <input
                  type="text"
                  autoFocus
                  className="min-w-0 flex-1 rounded-md border border-black/[0.08] bg-white px-2 py-1 text-xs text-zinc-900 placeholder:text-zinc-400 dark:border-white/[0.09] dark:bg-[#16181c] dark:text-zinc-100 dark:placeholder:text-zinc-500 focus:outline-none"
                  placeholder="Space name..."
                  value={newSpaceName}
                  onInput={(e) => setNewSpaceName(e.currentTarget.value)}
                  onKeyDown={(e) => {
                    if (e.key === 'Enter' && newSpaceName.trim()) {
                      e.preventDefault();
                      const name = newSpaceName.trim();
                      onCreateFolder(name);
                      onSelectFolder(name);
                      setNewSpaceName('');
                      setCreating(false);
                      setOpen(false);
                    } else if (e.key === 'Escape') {
                      e.stopPropagation();
                      setCreating(false);
                      setNewSpaceName('');
                    }
                  }}
                />
                <button
                  type="button"
                  disabled={!newSpaceName.trim()}
                  onClick={() => {
                    const name = newSpaceName.trim();
                    if (!name) return;
                    onCreateFolder(name);
                    onSelectFolder(name);
                    setNewSpaceName('');
                    setCreating(false);
                    setOpen(false);
                  }}
                  className="bencho-tactile shrink-0 rounded-md bg-zinc-900 px-2 py-1 text-[11px] font-medium text-white hover:bg-zinc-800 disabled:opacity-40 dark:bg-zinc-100 dark:text-zinc-900 dark:hover:bg-white cursor-pointer"
                >
                  Add
                </button>
              </div>
            ) : (
              <button
                type="button"
                onClick={() => {
                  if (canCreate) {
                    onCreateFolder(trimmedSearch);
                    onSelectFolder(trimmedSearch);
                    setSearch('');
                    setOpen(false);
                  } else {
                    setCreating(true);
                    setNewSpaceName('');
                  }
                }}
                className="flex w-full items-center gap-2 text-left text-[11.5px] font-medium text-zinc-600 hover:text-zinc-900 dark:text-zinc-400 dark:hover:text-zinc-100 cursor-pointer"
              >
                <AppIcon icon={FolderAddIcon} size={13} />
                <span>New space</span>
              </button>
            )}
          </div>
        </div>
      )}
    </div>
  );
}
