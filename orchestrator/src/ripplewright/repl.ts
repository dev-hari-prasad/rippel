import { execFile } from 'node:child_process';
import { promisify } from 'node:util';
import type { RipplewrightPage } from './ripplewright-page.js';
import { runRipplewrightRepl } from './ripplewright-page.js';

const execFileAsync = promisify(execFile);

export interface MinimalBrowserMcpTool {
  name: 'browser_snapshot' | 'browser_act' | 'browser_eval' | 'browser_status';
  description: string;
}

/**
 * 4-tool minimal Browser MCP surface for sandboxed clients that cannot use
 * the full `repl` + `bash` surface.
 */
export const MINIMAL_BROWSER_MCP_TOOLS: MinimalBrowserMcpTool[] = [
  {
    name: 'browser_snapshot',
    description: 'Capture a compact accessibility + DOM snapshot with virtual refs.',
  },
  {
    name: 'browser_act',
    description: 'Execute click, fill, select, or goto using virtual refs.',
  },
  {
    name: 'browser_eval',
    description: 'Evaluate a short JS expression in the active page.',
  },
  {
    name: 'browser_status',
    description: 'Return recent console errors, network requests, and signals.',
  },
];

export class RipplewrightHarness {
  constructor(
    private readonly page: RipplewrightPage,
    private readonly bindings: Record<string, unknown> = {},
  ) {}

  async repl(code: string) {
    return runRipplewrightRepl({
      code,
      page: this.page,
      bindings: this.bindings,
    });
  }

  async bash(command: string, cwd: string) {
    const { stdout, stderr } = await execFileAsync('/bin/zsh', ['-c', command], {
      cwd,
      timeout: 30_000,
      maxBuffer: 1024 * 1024,
    });
    const combined = [stdout, stderr].filter(Boolean).join('\n');
    return this.page.formatOutput(combined || '(no output)');
  }
}
