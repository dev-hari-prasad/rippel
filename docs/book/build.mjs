#!/usr/bin/env node
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const css = fs.readFileSync(path.join(__dirname, 'styles.css'), 'utf8');

const chapters = [
  { id: 'ch01', num: '01', title: 'Why Chromium Has Twenty Processes' },
  { id: 'ch02', num: '02', title: 'From Click to Pixels: Life of a Navigation' },
  { id: 'ch03', num: '03', title: 'Inside the Renderer: Blink and the Paint Pipeline' },
  { id: 'ch04', num: '04', title: 'V8: How JavaScript Runs Fast (and Eats RAM)' },
  { id: 'ch05', num: '05', title: 'The GPU Process, Skia Graphite, and Metal' },
  { id: 'ch06', num: '06', title: 'Networking, DNS, and the uBlock IPC Tax' },
  { id: 'ch07', num: '07', title: 'Cold Startup, Profiles, and SQLite' },
  { id: 'ch08', num: '08', title: 'Compilers, PGO, ThinLTO, and Orderfiles' },
  { id: 'ch09', num: '09', title: 'Finch, Feature Flags, and Memory Management' },
  { id: 'ch10', num: '10', title: 'Ripple’s Agent Layer, CDP, Go Sidecar & WebUI' },
];

const chapterHtml = chapters
  .map((ch) => {
    const file = path.join(__dirname, `${ch.id}.html`);
    if (!fs.existsSync(file)) {
      throw new Error(`Missing chapter file: ${file}`);
    }
    return fs.readFileSync(file, 'utf8');
  })
  .join('\n\n');

const tocItems = chapters
  .map(
    (ch) =>
      `<li><a href="#${ch.id}"><span class="toc-num">${ch.num}</span><span>${ch.title}</span></a></li>`
  )
  .join('\n          ');

const fullHtml = `<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>Chromium from Scratch — How Your Browser Actually Works</title>
  <link rel="preconnect" href="https://fonts.googleapis.com" />
  <link rel="preconnect" href="https://fonts.gstatic.com" crossorigin />
  <link href="https://fonts.googleapis.com/css2?family=Inter:wght@400;500;600;700&family=JetBrains+Mono:wght@400;500;600&family=Newsreader:ital,opsz,wght@0,6..72,400;0,6..72,600;1,6..72,400&display=swap" rel="stylesheet" />
  <style>
${css}
  </style>
</head>
<body>
  <div id="reading-progress"></div>
  <div class="book-shell">
    <aside class="toc-sidebar" aria-label="Table of Contents">
      <div class="toc-brand">
        <div class="toc-kicker">Systems Handbook</div>
        <h1 class="toc-title">Chromium from Scratch</h1>
      </div>
      <nav>
        <ul class="toc-nav">
          <li><a href="#cover"><span class="toc-num">00</span><span>Cover &amp; How to Read This</span></a></li>
          ${tocItems}
        </ul>
      </nav>
      <div class="toc-actions">
        <div class="reader-controls">
          <div class="control-row">
            <span class="control-label">Theme</span>
            <div class="segmented" role="group" aria-label="Theme">
              <button type="button" id="theme-light" onclick="setTheme('light')">Light</button>
              <button type="button" id="theme-dark" onclick="setTheme('dark')">Dark</button>
            </div>
          </div>
          <div class="control-row">
            <span class="control-label">Text Size</span>
            <div class="segmented" role="group" aria-label="Font size">
              <button type="button" onclick="adjustFontSize(-1)" aria-label="Decrease font size">A−</button>
              <span class="font-size-val" id="font-size-label">15.5</span>
              <button type="button" onclick="adjustFontSize(1)" aria-label="Increase font size">A+</button>
              <button type="button" onclick="resetFontSize()" aria-label="Reset font size" title="Reset">↺</button>
            </div>
          </div>
        </div>
        <button class="btn-print" onclick="window.print()">Print / Save as PDF Book</button>
        <div class="toc-meta">
          Written specifically for the Ripple / Ripple Chromium 159 fork. Self-contained single file—works offline.
        </div>
      </div>
    </aside>

    <main class="book-main">
      <div class="book-container">
        <header id="cover" class="book-cover">
          <div class="cover-eyebrow">A Ground-Up Field Guide to Browser Engineering</div>
          <h1 class="cover-title">Chromium from Scratch</h1>
          <p class="cover-subtitle">
            How a modern browser actually turns bytes into pixels, why it eats gigabytes of RAM, where every millisecond goes, and how your Ripple / Ripple fork fits together from the silicon up.
          </p>
          <div class="cover-meta-grid">
            <div class="cover-meta-item">
              <div class="cover-meta-label">Target Codebase</div>
              <div class="cover-meta-value">Ripple / Ripple (Chromium 159)</div>
            </div>
            <div class="cover-meta-item">
              <div class="cover-meta-label">Scope</div>
              <div class="cover-meta-value">10 Chapters · 16+ Diagrams</div>
            </div>
            <div class="cover-meta-item">
              <div class="cover-meta-label">Prerequisite</div>
              <div class="cover-meta-value">None — built from first principles</div>
            </div>
          </div>

          <div class="callout mental-model" style="margin-top: 32px;">
            <div class="callout-title">How to Read This Book</div>
            <p>
              Chromium is roughly 35 million lines of C++. Nobody keeps it all in their head, and you do not need to. What you actually need is a sharp mental model of the ten moving parts that decide whether a browser feels snappy or sluggish: OS processes, navigation, Blink’s rendering pipeline, V8, the GPU process, networking and adblocking, cold startup, compilers and PGO, Finch and memory management, and Ripple’s own agent layer.
            </p>
            <p>
              Every chapter starts from zero—no assumed C++ or browser background—and ends by pointing at the exact files inside your repository where those mechanisms live. By the time you finish Chapter 10, every single optimization we talked about earlier will read like plain English.
            </p>
          </div>
        </header>

        ${chapterHtml}
      </div>
    </main>
  </div>

  <script>
    (function () {
      const DEFAULT_FONT = 15.5;
      const MIN_FONT = 12.5;
      const MAX_FONT = 21.5;

      function applyTheme(theme) {
        document.documentElement.setAttribute('data-theme', theme);
        const lightBtn = document.getElementById('theme-light');
        const darkBtn = document.getElementById('theme-dark');
        if (lightBtn) lightBtn.classList.toggle('active', theme === 'light');
        if (darkBtn) darkBtn.classList.toggle('active', theme === 'dark');
        try { localStorage.setItem('chromium-book-theme', theme); } catch (_) {}
      }

      function applyFontSize(px) {
        const clamped = Math.max(MIN_FONT, Math.min(MAX_FONT, Math.round(px * 2) / 2));
        document.documentElement.style.fontSize = clamped + 'px';
        const label = document.getElementById('font-size-label');
        if (label) label.textContent = String(clamped);
        try { localStorage.setItem('chromium-book-font', String(clamped)); } catch (_) {}
      }

      window.setTheme = applyTheme;
      window.adjustFontSize = function (delta) {
        const cur = parseFloat(document.documentElement.style.fontSize) || DEFAULT_FONT;
        applyFontSize(cur + delta);
      };
      window.resetFontSize = function () { applyFontSize(DEFAULT_FONT); };

      let savedTheme = null;
      let savedFont = null;
      try {
        savedTheme = localStorage.getItem('chromium-book-theme');
        savedFont = parseFloat(localStorage.getItem('chromium-book-font'));
      } catch (_) {}

      const initialTheme = savedTheme || (window.matchMedia && window.matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light');
      applyTheme(initialTheme);
      applyFontSize(Number.isFinite(savedFont) ? savedFont : DEFAULT_FONT);

      const bar = document.getElementById('reading-progress');
      const links = Array.from(document.querySelectorAll('.toc-nav a'));
      const sections = links
        .map((a) => document.querySelector(a.getAttribute('href')))
        .filter(Boolean);

      function onScroll() {
        const doc = document.documentElement;
        const max = doc.scrollHeight - doc.clientHeight;
        const pct = max > 0 ? (doc.scrollTop / max) * 100 : 0;
        bar.style.width = pct.toFixed(2) + '%';

        let currentId = sections[0]?.id;
        for (const sec of sections) {
          const rect = sec.getBoundingClientRect();
          if (rect.top <= 140) currentId = sec.id;
        }
        for (const a of links) {
          a.classList.toggle('active', a.getAttribute('href') === '#' + currentId);
        }
      }

      window.addEventListener('scroll', onScroll, { passive: true });
      onScroll();
    })();
  </script>
</body>
</html>
`;

const outPath = path.join(__dirname, '..', 'chromium-from-scratch.html');
fs.writeFileSync(outPath, fullHtml, 'utf8');
const kb = (Buffer.byteLength(fullHtml, 'utf8') / 1024).toFixed(1);
console.log(`Built ${outPath} (${kb} KB)`);
