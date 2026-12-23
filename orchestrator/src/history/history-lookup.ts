import { execFile } from 'node:child_process';
import { promisify } from 'node:util';

const execFileAsync = promisify(execFile);

export interface HistoryEntry {
  url: string;
  title: string;
  visitCount: number;
  lastVisitTime: number;
}

/**
 * On-demand read-only SQLite query over Ripple's local History database.
 * Uses immutable read-only URI mode so it never locks or mutates the browser DB.
 */
export async function searchHistory(params: {
  historyDbPath: string;
  query: string;
  limit?: number;
}): Promise<HistoryEntry[]> {
  const limit = Math.min(Math.max(params.limit ?? 20, 1), 100);
  const safeQuery = params.query.replace(/'/g, "''");
  const sql = `
    SELECT url, title, visit_count AS visitCount, last_visit_time AS lastVisitTime
    FROM urls
    WHERE url LIKE '%${safeQuery}%' OR title LIKE '%${safeQuery}%'
    ORDER BY last_visit_time DESC
    LIMIT ${limit};
  `;

  const uri = `file:${params.historyDbPath}?mode=ro&immutable=1`;
  const { stdout } = await execFileAsync('sqlite3', ['-json', uri, sql], {
    timeout: 5_000,
  });

  const trimmed = stdout.trim();
  if (!trimmed) return [];
  return JSON.parse(trimmed) as HistoryEntry[];
}
