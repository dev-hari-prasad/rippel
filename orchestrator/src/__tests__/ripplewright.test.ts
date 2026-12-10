import { EventEmitter } from 'node:events';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { describe, expect, it } from 'vitest';
import type { CdpTransport } from '../ripplewright/cdp-client.js';
import {
  BrowserRefStaleError,
  RipplewrightPage,
  redactHeaders,
  runRipplewrightRepl,
} from '../ripplewright/ripplewright-page.js';
import { buildCompactSnapshot } from '../ripplewright/snapshotter.js';

class MockCdpTransport extends EventEmitter implements CdpTransport {
  calls: Array<{ method: string; params?: Record<string, unknown> }> = [];

  async send<T = Record<string, unknown>>(
    method: string,
    params?: Record<string, unknown>,
  ): Promise<T> {
    this.calls.push({ method, params });
    if (method === 'Accessibility.getFullAXTree') {
      return {
        nodes: [
          {
            nodeId: '1',
            role: { type: 'role', value: 'RootWebArea' },
            childIds: ['2', '3', '4'],
          },
          {
            nodeId: '2',
            role: { type: 'role', value: 'generic' },
            name: { type: 'computedString', value: 'Clickable Card' },
            backendDOMNodeId: 102,
          },
          {
            nodeId: '3',
            role: { type: 'role', value: 'textbox' },
            name: { type: 'computedString', value: 'Password' },
            value: { type: 'string', value: 'SuperSecret123!' },
            backendDOMNodeId: 103,
          },
          {
            nodeId: '4',
            role: { type: 'role', value: 'button' },
            name: { type: 'computedString', value: 'Submit' },
            backendDOMNodeId: 104,
          },
        ],
      } as T;
    }
    if (method === 'DOMSnapshot.captureSnapshot') {
      return {
        strings: ['DIV', 'INPUT', 'type', 'password', 'BUTTON'],
        documents: [
          {
            nodes: {
              backendNodeId: [102, 103, 104],
              nodeName: [0, 1, 4],
              attributes: [[], [2, 3], []],
              isClickable: { index: [0, 2] },
            },
            layout: {
              nodeIndex: [0, 1, 2],
              bounds: [
                [10, 10, 100, 30],
                [10, 50, 200, 30],
                [10, 90, 80, 30],
              ],
            },
          },
        ],
      } as T;
    }
    if (method === 'Runtime.evaluate') {
      return {
        result: {
          value: {
            url: 'http://127.0.0.1:4100/login',
            title: 'Login',
            webMcpTools: [{ name: 'searchDocs' }],
          },
        },
      } as T;
    }
    return {} as T;
  }

  async close(): Promise<void> {}
}

describe('Ripplewright Snapshotter & Page', () => {
  it('elevates clickable divs, redacts passwords, and includes WebMCP tools', () => {
    const snap = buildCompactSnapshot({
      generation: 1,
      url: 'https://example.test/login',
      title: 'Test Login',
      frames: [
        {
          frameId: 'f0',
          nodes: [
            {
              nodeId: '1',
              role: { type: 'role', value: 'RootWebArea' },
              childIds: ['2', '3'],
            },
            {
              nodeId: '2',
              role: { type: 'role', value: 'generic' },
              name: { type: 'computedString', value: 'Clickable Div' },
              backendDOMNodeId: 10,
            },
            {
              nodeId: '3',
              role: { type: 'role', value: 'textbox' },
              name: { type: 'computedString', value: 'Password' },
              value: { type: 'string', value: 'hunter2' },
              backendDOMNodeId: 11,
            },
          ],
          domMeta: new Map([
            [10, { backendDOMNodeId: 10, tagName: 'DIV', clickable: true }],
            [
              11,
              {
                backendDOMNodeId: 11,
                tagName: 'INPUT',
                inputType: 'password',
              },
            ],
          ]),
        },
      ],
      webMcpTools: [{ name: 'searchDocs' }],
    });

    expect(snap.text).toContain('[WebMCP tools]: searchDocs');
    expect(snap.text).toContain('[f0:e1] button "Clickable Div"');
    expect(snap.text).toContain('value="••••••"');
    expect(snap.text).not.toContain('hunter2');
  });

  it('throws browser_ref_stale on generation drift and executes trusted clicks', async () => {
    const cdp = new MockCdpTransport();
    const tmpDir = await fs.mkdtemp(path.join(os.tmpdir(), 'ripple-page-'));
    const page = new RipplewrightPage({
      cdp,
      artifactDir: tmpDir,
      downloadDir: tmpDir,
    });

    const snap = await page.snapshot();
    expect(snap.refs.has('f0:e1')).toBe(true);

    await page.clickRef('f0:e1');
    const mouseCalls = cdp.calls.filter(
      (c) => c.method === 'Input.dispatchMouseEvent',
    );
    expect(mouseCalls.map((c) => c.params?.type)).toEqual([
      'mouseMoved',
      'mousePressed',
      'mouseReleased',
    ]);

    await page.goto('http://127.0.0.1:4100/next');
    await expect(page.clickRef('f0:e1')).rejects.toThrow(BrowserRefStaleError);
  });

  it('redacts sensitive network headers and offloads >4KB outputs', async () => {
    const redacted = redactHeaders({
      Authorization: 'Bearer secret-token',
      Cookie: 'session=abc',
      'Content-Type': 'application/json',
    });
    expect(redacted.Authorization).toBe('[REDACTED]');
    expect(redacted.Cookie).toBe('[REDACTED]');
    expect(redacted['Content-Type']).toBe('application/json');

    const cdp = new MockCdpTransport();
    const tmpDir = await fs.mkdtemp(path.join(os.tmpdir(), 'ripple-art-'));
    const page = new RipplewrightPage({ cdp, artifactDir: tmpDir });
    page.pushSignal('console_error', 'TypeError: boom');

    const res = await runRipplewrightRepl({
      code: `return 'a'.repeat(5000);`,
      page,
    });
    expect(res.artifactPath).toBeTruthy();
    expect(res.output).toContain('[signals] console_error: TypeError: boom');
  });
});
