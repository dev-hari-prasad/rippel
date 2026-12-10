import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';

export interface SkillDefinition {
  name: string;
  description: string;
  filePath: string;
  body: string;
}

const BUILTIN_SKILLS: Array<{ name: string; description: string; body: string }> = [
  {
    name: 'qa-staging',
    description: 'Run an end-to-end staging smoke check in a silent 1440x900 tab.',
    body: '1. Open the staging URL in a dedicated Helium Container.\n2. Run `page.snapshot()` and verify key interactive flows.\n3. Check `page.getErrors()` and `page.getRequests()` for 5xx/console errors.',
  },
  {
    name: 'triage-ci',
    description: 'Inspect failing CI logs, reproduce locally in worktree, and propose fix.',
    body: '1. Read failing CI job output.\n2. Reproduce failure in the isolated `.ripple/worktrees/<thread-id>` worktree.\n3. Patch, re-run tests, and summarize diff.',
  },
  {
    name: 'release-check',
    description: 'Verify build, tests, and bundle health before tagging a release.',
    body: '1. Run `npm test` and typechecks in the worktree.\n2. Verify no secrets or unredacted tokens exist in logs.\n3. Request Final Confirm before pushing tags.',
  },
];

/**
 * Progressive-disclosure SKILL.md runner for `/qa-staging`, `/triage-ci`,
 * `/release-check`, and custom user/repo skills.
 */
export class SkillsRunner {
  constructor(
    private readonly globalSkillsDir = path.join(os.homedir(), '.ripple', 'skills'),
  ) {}

  async listSkills(repoPath?: string): Promise<SkillDefinition[]> {
    const map = new Map<string, SkillDefinition>();
    for (const b of BUILTIN_SKILLS) {
      map.set(b.name, { ...b, filePath: 'builtin' });
    }

    const dirs = [this.globalSkillsDir];
    if (repoPath) dirs.push(path.join(repoPath, '.ripple', 'skills'));

    for (const dir of dirs) {
      try {
        const entries = await fs.readdir(dir, { withFileTypes: true });
        for (const entry of entries) {
          if (!entry.isDirectory()) continue;
          const skillMd = path.join(dir, entry.name, 'SKILL.md');
          try {
            const raw = await fs.readFile(skillMd, 'utf8');
            map.set(entry.name, {
              name: entry.name,
              description: extractFirstLine(raw),
              filePath: skillMd,
              body: raw,
            });
          } catch {
            // No SKILL.md in subdir
          }
        }
      } catch {
        // Directory does not exist
      }
    }

    return Array.from(map.values());
  }

  async resolveSlashCommand(
    input: string,
    repoPath?: string,
  ): Promise<{ skill?: SkillDefinition; prompt: string }> {
    const trimmed = input.trim();
    if (!trimmed.startsWith('/')) {
      return { prompt: input };
    }
    const [cmd, ...rest] = trimmed.slice(1).split(/\s+/);
    const skills = await this.listSkills(repoPath);
    const match = skills.find((s) => s.name === cmd);
    if (!match) {
      return { prompt: input };
    }
    const extra = rest.join(' ').trim();
    const prompt = [
      `[Skill: /${match.name}]`,
      match.body,
      extra ? `\nUser instructions: ${extra}` : '',
    ]
      .filter(Boolean)
      .join('\n');
    return { skill: match, prompt };
  }
}

function extractFirstLine(md: string): string {
  for (const line of md.split('\n')) {
    const t = line.replace(/^#+\s*/, '').trim();
    if (t && !t.startsWith('---')) return t;
  }
  return 'Custom skill';
}
