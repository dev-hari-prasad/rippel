import { useEffect, useState } from 'preact/hooks';
import { hex, type Palette } from './water';

// Colours for the water surface, one palette per screen. They follow the
// system appearance: Pastel (soft, chalky, dark ink) in light mode and Dark
// pastel (the same dusty tones deepened: plum, slate, moss) in dark mode.

export type Theme = 'pastel' | 'darkPastel';
export type Screen = 'welcome' | 'import' | 'apps' | 'agent' | 'home' | 'done';
export interface ScreenPalette extends Palette {
  /** Text colour for anything drawn straight on the water. */
  ink: 'light' | 'dark';
}

const p = (base: string, a: string, b: string, c: string, ink: 'light' | 'dark' = 'light'): ScreenPalette => ({
  base: hex(base),
  a: hex(a),
  b: hex(b),
  c: hex(c),
  ink,
});

export const PALETTES: Record<Theme, Record<Screen, ScreenPalette>> = {
  pastel: {
    welcome: p('#e8e3f3', '#cddcf3', '#f3d7df', '#d9ece3', 'dark'),
    import: p('#dfe6f2', '#c7d5ee', '#e4def4', '#d3e6ec', 'dark'),
    apps: p('#dfece5', '#c9e3d6', '#e8efd8', '#d3e4ea', 'dark'),
    agent: p('#e6e0f2', '#d5cbee', '#f0dae5', '#dcd8f2', 'dark'),
    home: p('#f3e6da', '#efd3c3', '#f2e0c4', '#e8d6e1', 'dark'),
    done: p('#e8e3f3', '#cddcf3', '#f3d7df', '#d9ece3', 'dark'),
  },
  darkPastel: {
    welcome: p('#221d36', '#4a4380', '#7a4f73', '#2f5d5a'),
    import: p('#1a2036', '#3c5185', '#544883', '#2f5a6e'),
    apps: p('#172a25', '#2f6655', '#5a6a3e', '#2e566a'),
    agent: p('#241c38', '#5a4890', '#7d4a70', '#45438a'),
    home: p('#2e201f', '#7a5140', '#776039', '#5f405c'),
    done: p('#221d36', '#4a4380', '#7a4f73', '#2f5d5a'),
  },
};

const DARK = '(prefers-color-scheme: dark)';

/** Pastel or Dark pastel, following the OS (and browser) appearance live. */
export function useTheme(): Theme {
  const [dark, setDark] = useState(() => window.matchMedia(DARK).matches);
  useEffect(() => {
    const mq = window.matchMedia(DARK);
    const on = () => setDark(mq.matches);
    mq.addEventListener('change', on);
    return () => mq.removeEventListener('change', on);
  }, []);
  return dark ? 'darkPastel' : 'pastel';
}

// The glass panel's edge. Undecided options get a toggle in the dev preview
// (DesignLab.tsx); the shipped bundle always uses the defaults.
export type EdgeMotion = 'ripple' | 'static';
export const DEFAULT_EDGE_MOTION: EdgeMotion = 'static';
export const EDGE_SHAPES = ['straight', 'concave', 'convex', 'wave', 'fade', 'seam', 'mist', 'faded convex', 'faded concave', 'faded seam'] as const;
export type EdgeShape = (typeof EDGE_SHAPES)[number];
export const DEFAULT_EDGE_SHAPE: EdgeShape = 'faded convex';

function devSetting<T extends string>(key: string, fallback: T, allowed: readonly T[]) {
  const event = `ob-setting-${key}`;
  const read = (): T => {
    void allowed;
    return fallback;
  };
  const set = (v: T) => {
    localStorage.setItem(key, v);
    window.dispatchEvent(new CustomEvent(event, { detail: v }));
  };
  const use = (): T => {
    const [v, setV] = useState<T>(read);
    useEffect(() => {
      const on = (ev: Event) => setV((ev as CustomEvent<T>).detail);
      window.addEventListener(event, on);
      return () => window.removeEventListener(event, on);
    }, []);
    return v;
  };
  return { set, use };
}

const motion = devSetting<EdgeMotion>('ob_edge_motion', DEFAULT_EDGE_MOTION, ['ripple', 'static']);
export const setEdgeMotion = motion.set;
export const useEdgeMotion = motion.use;

const shape = devSetting<EdgeShape>('ob_edge_shape', DEFAULT_EDGE_SHAPE, EDGE_SHAPES);
export const setEdgeShape = shape.set;
export const useEdgeShape = shape.use;
