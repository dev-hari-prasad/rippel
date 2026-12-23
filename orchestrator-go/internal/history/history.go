// Package history performs read-only lookups over Ripple's local History
// SQLite database through the system sqlite3 CLI in immutable read-only URI
// mode, so the browser DB is never locked or mutated and the binary stays
// CGO-free.
package history

import (
	"context"
	"encoding/json"
	"fmt"
	"os/exec"
	"strings"
	"time"
)

// Entry is one History row.
type Entry struct {
	URL           string `json:"url"`
	Title         string `json:"title"`
	VisitCount    int64  `json:"visitCount"`
	LastVisitTime int64  `json:"lastVisitTime"`
}

// SearchParams are the inputs of Search.
type SearchParams struct {
	HistoryDBPath string
	Query         string
	Limit         int // clamped to 1..100, default 20
}

// Search runs a LIKE query over url/title ordered by last visit.
func Search(ctx context.Context, p SearchParams) ([]Entry, error) {
	limit := p.Limit
	if limit == 0 {
		limit = 20
	}
	limit = min(max(limit, 1), 100)
	q := strings.ReplaceAll(p.Query, "'", "''")
	sql := fmt.Sprintf(`
    SELECT url, title, visit_count AS visitCount, last_visit_time AS lastVisitTime
    FROM urls
    WHERE url LIKE '%%%s%%' OR title LIKE '%%%s%%'
    ORDER BY last_visit_time DESC
    LIMIT %d;
  `, q, q, limit)
	uri := "file:" + p.HistoryDBPath + "?mode=ro&immutable=1"

	ctx, cancel := context.WithTimeout(ctx, 5*time.Second)
	defer cancel()
	out, err := exec.CommandContext(ctx, "sqlite3", "-json", uri, sql).Output()
	if err != nil {
		return nil, fmt.Errorf("sqlite3 history query: %w", err)
	}
	trimmed := strings.TrimSpace(string(out))
	if trimmed == "" {
		return []Entry{}, nil
	}
	var entries []Entry
	if err := json.Unmarshal([]byte(trimmed), &entries); err != nil {
		return nil, fmt.Errorf("parse history rows: %w", err)
	}
	return entries, nil
}
