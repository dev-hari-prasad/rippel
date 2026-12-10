import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { describe, expect, it } from 'vitest';
import { MarkdownMemory } from '../memory/markdown-memory.js';
import { SkillsRunner } from '../skills/skills-runner.js';

describe('Evals Fixtures, Markdown Memory & SkillsRunner', () => {
  it('ships 15+ local HTML eval fixtures', async () => {
    const fixturesDir = path.resolve(
      import.meta.dirname,
      '../../../evals/fixtures',
    );
    const files = (await fs.readdir(fixturesDir)).filter((f) =>
      f.endsWith('.html'),
    );
    expect(files.length).toBeGreaterThanOrEqual(15);
  });

  it('loads global and repo Markdown memory and resolves slash skills', async () => {
    const tmpDir = await fs.mkdtemp(path.join(os.tmpdir(), 'ripple-mem-'));
    const mem = new MarkdownMemory(path.join(tmpDir, 'global-mem'));
    await mem.saveMemory({
      scope: 'global',
      name: 'conventions.md',
      content: 'Always run vitest before committing.',
    });
    const loaded = await mem.loadAll();
    expect(mem.formatForPrompt(loaded)).toContain('Always run vitest');

    const skills = new SkillsRunner(path.join(tmpDir, 'skills'));
    const resolved = await skills.resolveSlashCommand('/qa-staging check login');
    expect(resolved.skill?.name).toBe('qa-staging');
    expect(resolved.prompt).toContain('page.snapshot()');
  });
});
