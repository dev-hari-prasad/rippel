import { useEffect, useState } from 'preact/hooks';

export type ThemePreference = 'light' | 'dark' | 'system';

function resolveIsDark(pref: ThemePreference): boolean {
  if (pref === 'dark') return true;
  if (pref === 'light') return false;
  return (
    typeof window !== 'undefined' &&
    window.matchMedia('(prefers-color-scheme: dark)').matches
  );
}

function applyTheme(pref: ThemePreference): boolean {
  const isDark = resolveIsDark(pref);
  const root = document.documentElement;
  root.classList.toggle('dark', isDark);
  root.style.colorScheme = isDark ? 'dark' : 'light';
  return isDark;
}

export function useTheme() {
  const [theme, setThemeState] = useState<ThemePreference>(() => {
    const saved = localStorage.getItem('ripple_theme');
    return saved === 'light' || saved === 'dark' || saved === 'system'
      ? saved
      : 'system';
  });
  const [isDark, setIsDark] = useState<boolean>(() => resolveIsDark(theme));

  useEffect(() => {
    setIsDark(applyTheme(theme));
    localStorage.setItem('ripple_theme', theme);

    if (theme !== 'system') return;
    const mq = window.matchMedia('(prefers-color-scheme: dark)');
    const onChange = () => setIsDark(applyTheme('system'));
    mq.addEventListener('change', onChange);
    return () => mq.removeEventListener('change', onChange);
  }, [theme]);

  function toggleDark() {
    setThemeState((prev) => (resolveIsDark(prev) ? 'light' : 'dark'));
  }

  return { theme, isDark, setTheme: setThemeState, toggleDark };
}
