import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';

export interface MemoryFile {
  scope: 'global' | 'repo';
  name: string;
  filePath: string;
  content: string;
}

/**
 * Loads plain editable Markdown memory files from ~/.ripple/memory/ and
 * <repo>/.ripple/memory/ for injection across all 4 BYOS providers.
 */
export class MarkdownMemory {
  private readonly globalDir: string;

  constructor(globalDir = path.join(os.homedir(), '.ripple', 'memory')) {
    this.globalDir = globalDir;
  }

  private async readDirMd(
    dir: string,
    scope: 'global' | 'repo',
  ): Promise<MemoryFile[]> {
    try {
      const entries = await fs.readdir(dir, { withFileTypes: true });
      const files: MemoryFile[] = [];
      for (const entry of entries) {
        if (!entry.isFile() || !entry.name.endsWith('.md')) continue;
        const filePath = path.join(dir, entry.name);
        const content = await fs.readFile(filePath, 'utf8');
        files.push({ scope, name: entry.name, filePath, content });
      }
      return files;
    } catch (err) {
      if ((err as NodeJS.ErrnoException).code === 'ENOENT') return [];
      throw err;
    }
  }

  async loadAll(repoPath?: string): Promise<MemoryFile[]> {
    const globalFiles = await this.readDirMd(this.globalDir, 'global');
    const repoFiles = repoPath
      ? await this.readDirMd(path.join(repoPath, '.ripple', 'memory'), 'repo')
      : [];
    return [...globalFiles, ...repoFiles];
  }

  async saveMemory(params: {
    scope: 'global' | 'repo';
    name: string;
    content: string;
    repoPath?: string;
  }): Promise<string> {
    const dir =
      params.scope === 'global'
        ? this.globalDir
        : path.join(params.repoPath ?? process.cwd(), '.ripple', 'memory');
    await fs.mkdir(dir, { recursive: true });
    const safeName = params.name.endsWith('.md')
      ? params.name
      : `${params.name}.md`;
    const filePath = path.join(dir, safeName);
    await fs.writeFile(filePath, params.content, 'utf8');
    return filePath;
  }

  formatForPrompt(files: MemoryFile[], maxChars = 6000): string {
    if (files.length === 0) return '';
    let out = '## Ripple Local Memory\n';
    for (const f of files) {
      const section = `\n### [${f.scope}] ${f.name}\n${f.content.trim()}\n`;
      if (out.length + section.length > maxChars) break;
      out += section;
    }
    return out;
  }
}
