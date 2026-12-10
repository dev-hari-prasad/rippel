import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import vm from 'node:vm';
import type { BrowserSignal } from '../types.js';
import type { CdpTransport } from './cdp-client.js';
import {
  buildCompactSnapshot,
  type CompactSnapshot,
  type RawAxNode,
  type SnapshotDomMeta,
  type SnapshotRefEntry,
} from './snapshotter.js';

export class BrowserRefStaleError extends Error {
  readonly code = 'browser_ref_stale';
  constructor(ref: string, expectedGen: number, actualGen: number) {
    super(
      `browser_ref_stale: ref "${ref}" belongs to generation ${expectedGen}, current generation is ${actualGen}. Run page.snapshot() again.`,
    );
    this.name = 'BrowserRefStaleError';
  }
}

export interface NetworkLogEntry {
  requestId: string;
  url: string;
  method: string;
  status?: number;
  headers: Record<string, string>;
  timestamp: number;
}

export interface ConsoleErrorEntry {
  level: string;
  text: string;
  url?: string;
  timestamp: number;
}

const REDACTED_HEADERS = new Set([
  'authorization',
  'cookie',
  'set-cookie',
  'x-api-key',
  'x-auth-token',
  'proxy-authorization',
]);

export function redactHeaders(
  headers: Record<string, unknown> | undefined,
): Record<string, string> {
  const out: Record<string, string> = {};
  if (!headers) return out;
  for (const [key, val] of Object.entries(headers)) {
    out[key] = REDACTED_HEADERS.has(key.toLowerCase())
      ? '[REDACTED]'
      : String(val ?? '');
  }
  return out;
}

export interface RipplewrightPageOptions {
  cdp: CdpTransport;
  sessionId?: string;
  artifactDir?: string;
  downloadDir?: string;
  ringBufferSize?: number;
}

export class RipplewrightPage {
  readonly cdp: CdpTransport;
  readonly sessionId?: string;
  private readonly artifactDir: string;
  private readonly downloadDir: string;
  private readonly ringBufferSize: number;

  private generation = 0;
  private lastSnapshot?: CompactSnapshot;
  private frameSessionMap = new Map<string, string | undefined>();
  private errors: ConsoleErrorEntry[] = [];
  private requests: NetworkLogEntry[] = [];
  private signals: BrowserSignal[] = [];
  private initialized = false;
  private pendingFiles: string[] = [];

  constructor(options: RipplewrightPageOptions) {
    this.cdp = options.cdp;
    this.sessionId = options.sessionId;
    this.artifactDir =
      options.artifactDir ?? path.join(os.homedir(), '.ripple', 'artifacts');
    this.downloadDir =
      options.downloadDir ?? path.join(os.homedir(), '.ripple', 'downloads');
    this.ringBufferSize = options.ringBufferSize ?? 100;
  }

  async init(): Promise<void> {
    if (this.initialized) return;
    this.initialized = true;

    await Promise.all([
      this.cdp.send('Page.enable', {}, this.sessionId),
      this.cdp.send('Runtime.enable', {}, this.sessionId),
      this.cdp.send('Network.enable', {}, this.sessionId),
      this.cdp.send('DOM.enable', {}, this.sessionId),
      this.cdp.send('Accessibility.enable', {}, this.sessionId),
    ]);

    await this.cdp
      .send(
        'Page.setInterceptFileChooserDialog',
        { enabled: true },
        this.sessionId,
      )
      .catch(() => undefined);

    await fs.mkdir(this.downloadDir, { recursive: true });
    await this.cdp
      .send(
        'Browser.setDownloadBehavior',
        {
          behavior: 'allowAndName',
          downloadPath: this.downloadDir,
          eventsEnabled: true,
        },
        this.sessionId,
      )
      .catch(() => undefined);

    this.cdp.on('Runtime.consoleAPICalled', (raw: unknown) => {
      const evt = raw as {
        type?: string;
        args?: Array<{ value?: unknown; description?: string }>;
      };
      if (evt.type === 'error') {
        const text = (evt.args ?? [])
          .map((a) => String(a.value ?? a.description ?? ''))
          .join(' ');
        this.pushError({ level: 'error', text, timestamp: Date.now() });
        this.pushSignal('console_error', text);
      }
    });

    this.cdp.on('Runtime.exceptionThrown', (raw: unknown) => {
      const evt = raw as {
        exceptionDetails?: { text?: string; url?: string };
      };
      const text = evt.exceptionDetails?.text ?? 'Uncaught exception';
      this.pushError({
        level: 'exception',
        text,
        url: evt.exceptionDetails?.url,
        timestamp: Date.now(),
      });
      this.pushSignal('console_error', text, evt.exceptionDetails?.url);
    });

    this.cdp.on('Network.requestWillBeSent', (raw: unknown) => {
      const evt = raw as {
        requestId: string;
        request: {
          url: string;
          method: string;
          headers?: Record<string, unknown>;
        };
      };
      this.pushRequest({
        requestId: evt.requestId,
        url: evt.request.url,
        method: evt.request.method,
        headers: redactHeaders(evt.request.headers),
        timestamp: Date.now(),
      });
    });

    this.cdp.on('Network.responseReceived', (raw: unknown) => {
      const evt = raw as {
        requestId: string;
        response: { status: number; headers?: Record<string, unknown> };
      };
      const entry = this.requests.find((r) => r.requestId === evt.requestId);
      if (entry) {
        entry.status = evt.response.status;
      }
    });

    this.cdp.on('Page.javascriptDialogOpening', (raw: unknown) => {
      const evt = raw as { type?: string; message?: string };
      this.pushSignal(
        'dialog',
        `${evt.type ?? 'alert'}: ${evt.message ?? ''}`,
      );
      // Non-blocking guard: dismiss automatically so CDP never hangs
      void this.cdp
        .send(
          'Page.handleJavaScriptDialog',
          { accept: evt.type !== 'confirm' },
          this.sessionId,
        )
        .catch(() => undefined);
    });

    this.cdp.on('Page.fileChooserOpened', (raw: unknown) => {
      const evt = raw as { backendNodeId?: number };
      if (this.pendingFiles.length > 0 && evt.backendNodeId !== undefined) {
        const files = [...this.pendingFiles];
        this.pendingFiles = [];
        void this.cdp
          .send(
            'DOM.setFileInputFiles',
            { files, backendNodeId: evt.backendNodeId },
            this.sessionId,
          )
          .catch(() => undefined);
      }
    });

    this.cdp.on('Page.windowOpen', (raw: unknown) => {
      const evt = raw as { url?: string };
      this.pushSignal('popup', `Popup opened: ${evt.url ?? ''}`, evt.url);
    });

    this.cdp.on('Browser.downloadWillBegin', (raw: unknown) => {
      const evt = raw as { suggestedFilename?: string; url?: string };
      this.pushSignal(
        'download',
        `Download started: ${evt.suggestedFilename ?? evt.url ?? ''}`,
        evt.url,
      );
    });
  }

  private pushError(entry: ConsoleErrorEntry): void {
    this.errors.push(entry);
    if (this.errors.length > this.ringBufferSize) {
      this.errors.shift();
    }
  }

  private pushRequest(entry: NetworkLogEntry): void {
    this.requests.push(entry);
    if (this.requests.length > this.ringBufferSize) {
      this.requests.shift();
    }
  }

  pushSignal(
    type: BrowserSignal['type'],
    detail: string,
    url?: string,
  ): void {
    this.signals.push({ type, detail, url, timestamp: Date.now() });
  }

  consumeSignalsFooter(): string {
    if (this.signals.length === 0) return '';
    const batch = this.signals.splice(0, this.signals.length);
    const formatted = batch.map((s) => `${s.type}: ${s.detail}`).join(' | ');
    return `\n[signals] ${formatted}`;
  }

  getErrors(): ConsoleErrorEntry[] {
    return [...this.errors];
  }

  getRequests(): NetworkLogEntry[] {
    return [...this.requests];
  }

  setNextUploadFiles(files: string[]): void {
    this.pendingFiles = files;
  }

  async goto(url: string): Promise<{ url: string }> {
    await this.init();
    this.generation += 1;
    await this.cdp.send('Page.navigate', { url }, this.sessionId);
    return { url };
  }

  private async captureFrameSnapshot(
    frameId: string,
    targetSessionId: string | undefined,
  ): Promise<{
    frameId: string;
    nodes: RawAxNode[];
    domMeta: Map<number, SnapshotDomMeta>;
    hasMfaField: boolean;
  }> {
    if (targetSessionId !== this.sessionId) {
      await Promise.all([
        this.cdp.send('Accessibility.enable', {}, targetSessionId).catch(() => undefined),
        this.cdp.send('DOM.enable', {}, targetSessionId).catch(() => undefined),
      ]);
    }

    const [axRes, domRes] = await Promise.all([
      this.cdp.send<{ nodes?: RawAxNode[] }>(
        'Accessibility.getFullAXTree',
        {},
        targetSessionId,
      ),
      this.cdp
        .send<{
          documents?: Array<{
            nodes?: {
              backendNodeId?: number[];
              nodeName?: number[];
              attributes?: number[][];
              isClickable?: { index?: number[] };
            };
            layout?: {
              nodeIndex?: number[];
              bounds?: number[][];
            };
          }>;
          strings?: string[];
        }>(
          'DOMSnapshot.captureSnapshot',
          { computedStyles: [], includeDOMRects: true },
          targetSessionId,
        )
        .catch(() => ({ documents: [], strings: [] })),
    ]);

    const domMeta = new Map<number, SnapshotDomMeta>();
    const strings = domRes.strings ?? [];
    const doc = domRes.documents?.[0];
    let hasMfaField = false;

    if (doc?.nodes?.backendNodeId) {
      const clickableSet = new Set(doc.nodes.isClickable?.index ?? []);
      const boundsMap = new Map<number, number[]>();
      doc.layout?.nodeIndex?.forEach((nodeIdx, i) => {
        const b = doc.layout?.bounds?.[i];
        if (b) boundsMap.set(nodeIdx, b);
      });

      doc.nodes.backendNodeId.forEach((backendId, idx) => {
        const tagIdx = doc.nodes?.nodeName?.[idx];
        const tagName = tagIdx !== undefined ? (strings[tagIdx] ?? '') : '';
        const rawAttrs = doc.nodes?.attributes?.[idx] ?? [];
        let inputType: string | undefined;
        for (let i = 0; i + 1 < rawAttrs.length; i += 2) {
          const attrName = strings[rawAttrs[i]]?.toLowerCase();
          const attrVal = strings[rawAttrs[i + 1]] ?? '';
          if (attrName === 'type') {
            inputType = attrVal;
          } else if (
            attrName === 'autocomplete' &&
            attrVal.toLowerCase() === 'one-time-code'
          ) {
            hasMfaField = true;
          }
        }
        const b = boundsMap.get(idx);
        domMeta.set(backendId, {
          backendDOMNodeId: backendId,
          tagName,
          inputType,
          clickable: clickableSet.has(idx),
          bounds: b
            ? { x: b[0], y: b[1], width: b[2], height: b[3] }
            : undefined,
        });
      });
    }

    return {
      frameId,
      nodes: axRes.nodes ?? [],
      domMeta,
      hasMfaField,
    };
  }

  async snapshot(): Promise<CompactSnapshot> {
    await this.init();
    this.generation += 1;
    this.frameSessionMap.clear();
    this.frameSessionMap.set('f0', this.sessionId);

    const childSessions = this.cdp.getChildSessions?.() ?? [];
    const frameSpecs: Array<{ frameId: string; sessionId: string | undefined }> =
      [{ frameId: 'f0', sessionId: this.sessionId }];

    childSessions.forEach((child, idx) => {
      const fid = `f${idx + 1}`;
      this.frameSessionMap.set(fid, child.sessionId);
      frameSpecs.push({ frameId: fid, sessionId: child.sessionId });
    });

    const [frameResults, metaRes] = await Promise.all([
      Promise.all(
        frameSpecs.map((spec) =>
          this.captureFrameSnapshot(spec.frameId, spec.sessionId),
        ),
      ),
      this.evaluate<{
        url: string;
        title: string;
        webMcpTools: Array<{ name: string; description?: string }>;
      }>(
        `(() => ({
          url: location.href,
          title: document.title,
          webMcpTools: (navigator.modelContext && typeof navigator.modelContext.listTools === 'function')
            ? navigator.modelContext.listTools()
            : []
        }))()`,
      ).catch(() => ({ url: '', title: '', webMcpTools: [] })),
    ]);

    if (frameResults.some((f) => f.hasMfaField)) {
      this.pushSignal(
        'mfa_detected',
        'One-time MFA / 2FA code input detected on page',
        metaRes.url,
      );
    }

    const snap = buildCompactSnapshot({
      generation: this.generation,
      url: metaRes.url,
      title: metaRes.title,
      frames: frameResults.map(({ frameId, nodes, domMeta }) => ({
        frameId,
        nodes,
        domMeta,
      })),
      webMcpTools: metaRes.webMcpTools,
    });
    this.lastSnapshot = snap;
    return snap;
  }

  resolveRef(ref: string): SnapshotRefEntry {
    if (!this.lastSnapshot) {
      throw new BrowserRefStaleError(ref, -1, this.generation);
    }
    if (this.lastSnapshot.generation !== this.generation) {
      throw new BrowserRefStaleError(
        ref,
        this.lastSnapshot.generation,
        this.generation,
      );
    }
    const entry = this.lastSnapshot.refs.get(ref);
    if (!entry) {
      throw new BrowserRefStaleError(
        ref,
        this.lastSnapshot.generation,
        this.generation,
      );
    }
    return entry;
  }

  private sessionForEntry(entry: SnapshotRefEntry): string | undefined {
    return this.frameSessionMap.get(entry.frameId) ?? this.sessionId;
  }

  private async getRefCenter(
    entry: SnapshotRefEntry,
  ): Promise<{ x: number; y: number }> {
    if (entry.bounds && entry.bounds.width > 0 && entry.bounds.height > 0) {
      return {
        x: entry.bounds.x + entry.bounds.width / 2,
        y: entry.bounds.y + entry.bounds.height / 2,
      };
    }
    if (entry.backendDOMNodeId !== undefined) {
      const targetSession = this.sessionForEntry(entry);
      const box = await this.cdp.send<{ model?: { content?: number[] } }>(
        'DOM.getBoxModel',
        { backendNodeId: entry.backendDOMNodeId },
        targetSession,
      );
      const c = box.model?.content;
      if (c && c.length >= 6) {
        return { x: (c[0] + c[4]) / 2, y: (c[1] + c[5]) / 2 };
      }
    }
    throw new Error(`Unable to compute coordinates for ref ${entry.ref}`);
  }

  async clickRef(ref: string): Promise<void> {
    const entry = this.resolveRef(ref);
    const targetSession = this.sessionForEntry(entry);
    const { x, y } = await this.getRefCenter(entry);
    await this.cdp.send(
      'Input.dispatchMouseEvent',
      { type: 'mouseMoved', x, y },
      targetSession,
    );
    await this.cdp.send(
      'Input.dispatchMouseEvent',
      { type: 'mousePressed', x, y, button: 'left', clickCount: 1 },
      targetSession,
    );
    await this.cdp.send(
      'Input.dispatchMouseEvent',
      { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 },
      targetSession,
    );
  }

  async fillRef(ref: string, text: string): Promise<void> {
    const entry = this.resolveRef(ref);
    const targetSession = this.sessionForEntry(entry);
    if (entry.backendDOMNodeId !== undefined) {
      await this.cdp.send(
        'DOM.focus',
        { backendNodeId: entry.backendDOMNodeId },
        targetSession,
      );
    } else {
      await this.clickRef(ref);
    }
    await this.cdp.send('Input.insertText', { text }, targetSession);
  }

  async selectRef(ref: string, value: string): Promise<void> {
    const entry = this.resolveRef(ref);
    const targetSession = this.sessionForEntry(entry);
    if (entry.backendDOMNodeId === undefined) {
      throw new Error(`Ref ${ref} has no backendDOMNodeId`);
    }
    const resolved = await this.cdp.send<{ object?: { objectId?: string } }>(
      'DOM.resolveNode',
      { backendNodeId: entry.backendDOMNodeId },
      targetSession,
    );
    const objectId = resolved.object?.objectId;
    if (!objectId) {
      throw new Error(`Could not resolve DOM node for ref ${ref}`);
    }
    await this.cdp.send(
      'Runtime.callFunctionOn',
      {
        objectId,
        functionDeclaration: `function(val) {
          this.value = val;
          this.dispatchEvent(new Event('input', { bubbles: true }));
          this.dispatchEvent(new Event('change', { bubbles: true }));
        }`,
        arguments: [{ value }],
      },
      targetSession,
    );
  }

  locator(selector: string) {
    return {
      click: async () => {
        await this.evaluate(
          `document.querySelector(${JSON.stringify(selector)})?.click()`,
        );
      },
      fill: async (value: string) => {
        await this.evaluate(
          `(() => {
            const el = document.querySelector(${JSON.stringify(selector)});
            if (!el) throw new Error('Locator not found');
            el.focus();
            el.value = ${JSON.stringify(value)};
            el.dispatchEvent(new Event('input', { bubbles: true }));
            el.dispatchEvent(new Event('change', { bubbles: true }));
          })()`,
        );
      },
      textContent: async (): Promise<string | null> => {
        return this.evaluate<string | null>(
          `document.querySelector(${JSON.stringify(selector)})?.textContent ?? null`,
        );
      },
    };
  }

  getByRole(role: string, options?: { name?: string }) {
    const findMatch = () => {
      if (!this.lastSnapshot) {
        throw new Error('Call page.snapshot() before getByRole()');
      }
      for (const entry of this.lastSnapshot.refs.values()) {
        if (entry.role !== role) continue;
        if (options?.name && !entry.name.includes(options.name)) continue;
        return entry;
      }
      throw new Error(`No element found for role=${role} name=${options?.name ?? ''}`);
    };
    return {
      click: () => this.clickRef(findMatch().ref),
      fill: (text: string) => this.fillRef(findMatch().ref, text),
      ref: () => findMatch().ref,
    };
  }

  getByText(text: string) {
    const findMatch = () => {
      if (!this.lastSnapshot) {
        throw new Error('Call page.snapshot() before getByText()');
      }
      for (const entry of this.lastSnapshot.refs.values()) {
        if (entry.name.includes(text)) return entry;
      }
      throw new Error(`No element found containing text="${text}"`);
    };
    return {
      click: () => this.clickRef(findMatch().ref),
      ref: () => findMatch().ref,
    };
  }

  async evaluate<T = unknown>(expression: string): Promise<T> {
    const res = await this.cdp.send<{
      result?: { value?: T };
      exceptionDetails?: { text?: string };
    }>(
      'Runtime.evaluate',
      { expression, returnByValue: true, awaitPromise: true },
      this.sessionId,
    );
    if (res.exceptionDetails) {
      throw new Error(res.exceptionDetails.text ?? 'Evaluation error');
    }
    return res.result?.value as T;
  }

  async waitForResponse(
    predicate: (entry: NetworkLogEntry) => boolean,
    timeoutMs = 10_000,
  ): Promise<NetworkLogEntry> {
    const start = Date.now();
    while (Date.now() - start < timeoutMs) {
      const match = this.requests.find((r) => r.status !== undefined && predicate(r));
      if (match) return match;
      await new Promise((r) => setTimeout(r, 50));
    }
    throw new Error(`Timed out after ${timeoutMs}ms waiting for response`);
  }

  async screenshot(options: { som?: boolean } = {}): Promise<{
    base64: string;
    somCount?: number;
  }> {
    let somCount: number | undefined;
    if (options.som && this.lastSnapshot) {
      const boxes = Array.from(this.lastSnapshot.refs.values())
        .filter((r) => r.bounds)
        .map((r) => ({ ref: r.ref, ...r.bounds! }));
      somCount = boxes.length;
      await this.evaluate(
        `(() => {
          const boxes = ${JSON.stringify(boxes)};
          const container = document.createElement('div');
          container.id = '__ripple_som_overlay__';
          container.style.cssText = 'position:fixed;inset:0;pointer-events:none;z-index:2147483647;';
          for (const b of boxes) {
            const tag = document.createElement('div');
            tag.textContent = b.ref;
            tag.style.cssText = 'position:fixed;left:' + b.x + 'px;top:' + b.y + 'px;border:2px solid #ef4444;background:rgba(239,68,68,0.12);color:#ef4444;font:bold 11px monospace;padding:1px 3px;';
            container.appendChild(tag);
          }
          document.body.appendChild(container);
        })()`,
      ).catch(() => undefined);
    }

    const res = await this.cdp.send<{ data: string }>(
      'Page.captureScreenshot',
      { format: 'png' },
      this.sessionId,
    );

    if (options.som) {
      await this.evaluate(
        `document.getElementById('__ripple_som_overlay__')?.remove()`,
      ).catch(() => undefined);
    }

    return { base64: res.data, somCount };
  }

  /**
   * Offloads outputs > 4 KB to an artifact file so LLM context stays lean.
   */
  async formatOutput(raw: string): Promise<{ output: string; artifactPath?: string }> {
    const footer = this.consumeSignalsFooter();
    if (Buffer.byteLength(raw, 'utf8') <= 4096) {
      return { output: `${raw}${footer}` };
    }
    await fs.mkdir(this.artifactDir, { recursive: true });
    const artifactPath = path.join(
      this.artifactDir,
      `ripple-out-${Date.now()}.txt`,
    );
    await fs.writeFile(artifactPath, raw, 'utf8');
    const preview = raw.slice(0, 1200);
    return {
      output: `${preview}\n...[truncated; full ${Buffer.byteLength(raw, 'utf8')} bytes saved to ${artifactPath}]${footer}`,
      artifactPath,
    };
  }
}

/**
 * Evaluates a Playwright-syntax JS snippet in a scoped VM context with `page`
 * (and optional `vault` / `computer`) bindings.
 */
export async function runRipplewrightRepl(params: {
  code: string;
  page: RipplewrightPage;
  bindings?: Record<string, unknown>;
}): Promise<{ output: string; artifactPath?: string }> {
  const logs: string[] = [];
  const sandbox = {
    page: params.page,
    ...(params.bindings ?? {}),
    console: {
      log: (...args: unknown[]) => logs.push(args.map(String).join(' ')),
      error: (...args: unknown[]) =>
        logs.push(`[err] ${args.map(String).join(' ')}`),
    },
  };

  const wrapped = `(async () => {\n${params.code}\n})()`;
  const result = await vm.runInNewContext(wrapped, sandbox, {
    timeout: 15_000,
  });

  const parts = [...logs];
  if (result !== undefined) {
    parts.push(
      typeof result === 'string' ? result : JSON.stringify(result, null, 2),
    );
  }
  return params.page.formatOutput(parts.join('\n') || 'OK');
}
