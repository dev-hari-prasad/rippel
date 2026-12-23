import { resolve } from 'node:path';
import { defineConfig } from 'vite';
import preact from '@preact/preset-vite';
import tailwindcss from '@tailwindcss/vite';

// Builds the first-run onboarding as a WebUI bundle for chrome://setup.
//
// The output goes straight into the Chromium overlay, where
// components/ripple_onboarding/resources.grd packs it into the browser.
// File names are fixed (no hashes) so the .grd never needs editing, and
// everything is one JS chunk because WebUI CSP blocks inline scripts.
const OUT = resolve(__dirname, '../core/chromium/components/ripple_onboarding/resources');

export default defineConfig({
  base: './',
  plugins: [preact(), tailwindcss()],
  build: {
    outDir: OUT,
    emptyOutDir: true,
    modulePreload: false,
    // Inline the font files (Gabarito, Caveat) into the CSS: the .grd only
    // ships onboarding.{html,js,css}.
    assetsInlineLimit: 96 * 1024,
    cssCodeSplit: false,
    rollupOptions: {
      input: { onboarding: resolve(__dirname, 'onboarding.html') },
      output: {
        inlineDynamicImports: true,
        entryFileNames: 'onboarding.js',
        assetFileNames: 'onboarding[extname]',
      },
    },
  },
});
