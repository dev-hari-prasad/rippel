package history

import (
	"context"
	"os/exec"
	"path/filepath"
	"testing"
)

func TestSearchReadOnly(t *testing.T) {
	if _, err := exec.LookPath("sqlite3"); err != nil {
		t.Skip("sqlite3 CLI not installed")
	}
	db := filepath.Join(t.TempDir(), "History")
	setup := `CREATE TABLE urls(url TEXT, title TEXT, visit_count INT, last_visit_time INT);
INSERT INTO urls VALUES('https://a.test/docs','Docs',3,100),('https://b.test','O''Reilly',1,200),('https://c.test','Other',1,300);`
	if out, err := exec.Command("sqlite3", db, setup).CombinedOutput(); err != nil {
		t.Fatalf("%v %s", err, out)
	}
	got, err := Search(context.Background(), SearchParams{HistoryDBPath: db, Query: "O'Reilly"})
	if err != nil || len(got) != 1 || got[0].URL != "https://b.test" {
		t.Fatalf("quote search %+v %v", got, err)
	}
	got, err = Search(context.Background(), SearchParams{HistoryDBPath: db, Query: ".test", Limit: 500})
	if err != nil || len(got) != 3 || got[0].LastVisitTime != 300 || got[2].VisitCount != 3 {
		t.Fatalf("ordered search %+v %v", got, err)
	}
	if got, err := Search(context.Background(), SearchParams{HistoryDBPath: db, Query: "zzz"}); err != nil || len(got) != 0 {
		t.Fatalf("empty %+v %v", got, err)
	}
}
