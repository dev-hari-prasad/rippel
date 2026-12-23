package orchestrator

import (
	"context"
	"encoding/json"
	"os"
	"path/filepath"
	"testing"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/config"
)

func TestConnectionFileWrittenOwnerOnlyAndRemoved(t *testing.T) {
	port := 0
	home := t.TempDir()
	d, err := Start(Options{Port: &port, BaseDir: home, Token: "tok-123", AgentSecrets: &config.MemorySecrets{}})
	if err != nil {
		t.Fatal(err)
	}
	path := filepath.Join(home, ConnectionFileName)
	st, err := os.Stat(path)
	if err != nil {
		t.Fatal(err)
	}
	if st.Mode().Perm() != 0o600 {
		t.Fatalf("mode %v, want 0600", st.Mode().Perm())
	}
	b, _ := os.ReadFile(path)
	var c struct{ URL, Token string }
	if err := json.Unmarshal(b, &c); err != nil || c.Token != "tok-123" || c.URL == "" {
		t.Fatalf("bad connection file: %s", b)
	}
	ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()
	if err := d.Stop(ctx); err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(path); !os.IsNotExist(err) {
		t.Fatalf("connection file not removed: %v", err)
	}
}
