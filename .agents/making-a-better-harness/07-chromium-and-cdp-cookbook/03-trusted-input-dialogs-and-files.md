# 07.3 — Trusted Input, File Choosers, JS Dialogs & Downloads

Naive CDP scripts hang permanently on `window.confirm()`, fail to upload files because `<input type="file">` opens an OS modal, or get ignored by React synthetic event handlers. Here are the exact CDP protocols to handle all four cleanly.

---

## 1. Trusted Input Events (`Input.*`) vs. Synthetic DOM Clicks

React/Angular/Vue and anti-bot checks distinguish `event.isTrusted === true` (from CDP `Input.*`) from `element.click()` (`isTrusted === false`):
- **Mouse click:** Send `Input.dispatchMouseEvent` sequence:
  1. `mouseMoved` to `(cx, cy)` (important for hover menus & behavioral checks!)
  2. `mousePressed` (`button: 'left'`, `clickCount: 1`)
  3. `mouseReleased` (`button: 'left'`, `clickCount: 1`)
- **Typing:**
  - Fast & Unicode-safe: focus target element, then `Input.insertText({ text })`.
  - Keystroke-sensitive inputs (autocomplete, keydown shortcuts, masked inputs): dispatch `keyDown` / `char` / `keyUp` via `Input.dispatchKeyEvent`.

---

## 2. Intercepting File Uploads (`Page.setInterceptFileChooserDialog`)

Never let `<input type="file">` pop open a blocking native macOS Finder dialog:
1. Enable on every attached session (including OOPIFs!):
   `Page.setInterceptFileChooserDialog({ enabled: true })`
2. Listen for `Page.fileChooserOpened` (`{ frameId, backendNodeId, mode }`).
3. Populate files programmatically via `DOM.setFileInputFiles({ files: ["/abs/path/file.png"], backendNodeId })` (scoped strictly to the active thread's allowed directories!).

---

## 3. Never Deadlock on `alert()` / `confirm()` / `prompt()`

1. Listen to `Page.javascriptDialogOpening` (`{ url, message, type, defaultPrompt }`).
2. Emit an immediate `[signal]` into the active turn (and expose `page.once('dialog', ...)` in `Ripplewright`!).
3. If no REPL handler responds within a short guard window (e.g., `2s`) or in headless routine mode, auto-handle via `Page.handleJavaScriptDialog({ accept: false })` or pause cleanly for user input — **never leave CDP blocked indefinitely**.

---

## 4. Managed Downloads (`Browser.setDownloadBehavior`)

Configure `Browser.setDownloadBehavior({ behavior: "allowAndName", downloadPath: "<thread_artifacts>/downloads", eventsEnabled: true })` on the thread's `browserContextId` (Helium Container!). Track `Browser.downloadWillBegin` and `Browser.downloadProgress` (`state: "completed"`) to emit steering signals with the exact local file path.
