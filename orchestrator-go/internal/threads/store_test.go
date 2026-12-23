package threads

import (
	"encoding/json"
	"os"
	"path/filepath"
	"strings"
	"testing"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
)

// Port of thread-store.test.ts.
func TestPersistsEventsAndReconstructsBranchPaths(t *testing.T) {
	store := New(t.TempDir())
	thread, err := store.CreateThread(CreateParams{Title: "Fix login bug", RepoPath: "/tmp/repo", Provider: types.ProviderCodex})
	if err != nil {
		t.Fatal(err)
	}
	if !strings.HasPrefix(thread.ThreadID, "thr_") || len(thread.ThreadID) != 12 {
		t.Fatalf("unexpected thread id %q", thread.ThreadID)
	}

	e1, err := store.AppendEvent(types.AgentEvent{ThreadID: thread.ThreadID, Type: types.EventTurnStart,
		Provider: types.ProviderCodex, Prompt: types.Ptr("Check login")})
	if err != nil {
		t.Fatal(err)
	}
	e2, _ := store.AppendEvent(types.AgentEvent{ThreadID: thread.ThreadID, ParentID: &e1.ID,
		Type: types.EventMessageDelta, Delta: types.Ptr("Inspecting...")})
	e2Alt, _ := store.AppendEvent(types.AgentEvent{ThreadID: thread.ThreadID, ParentID: &e1.ID,
		Type: types.EventMessageDelta, Delta: types.Ptr("Alternative branch")})

	branch, err := store.GetBranchPath(thread.ThreadID, e2Alt.ID)
	if err != nil {
		t.Fatal(err)
	}
	if len(branch) != 2 || branch[0].ID != e1.ID || branch[1].ID != e2Alt.ID {
		t.Fatalf("branch = %+v", branch)
	}
	for _, e := range branch {
		if e.ID == e2.ID {
			t.Fatal("branch must not contain sibling e2")
		}
	}
	all, _ := store.GetEvents(thread.ThreadID)
	if len(all) != 3 {
		t.Fatalf("len(all) = %d", len(all))
	}
}

func TestWireFormatMatchesTypeScript(t *testing.T) {
	dir := t.TempDir()
	store := New(dir)
	th, _ := store.CreateThread(CreateParams{Title: "t", RepoPath: "/r", Provider: types.ProviderCodex})
	_, _ = store.AppendEvent(types.AgentEvent{ThreadID: th.ThreadID, Type: types.EventMessageDelta, Delta: types.Ptr("")})

	raw, _ := os.ReadFile(filepath.Join(dir, "threads", th.ThreadID+".jsonl"))
	var m map[string]any
	if err := json.Unmarshal([]byte(strings.TrimSpace(string(raw))), &m); err != nil {
		t.Fatal(err)
	}
	if v, ok := m["parentId"]; !ok || v != nil {
		t.Fatalf("parentId must serialize as null, got %v (present=%v)", v, ok)
	}
	if v, ok := m["delta"]; !ok || v != "" {
		t.Fatalf("empty delta must still serialize, got %v", m)
	}
	for _, k := range []string{"provider", "prompt", "signal", "usage"} {
		if _, ok := m[k]; ok {
			t.Fatalf("unexpected key %q in %v", k, m)
		}
	}
	if !strings.HasPrefix(m["id"].(string), "evt_") || len(m["id"].(string)) != 16 {
		t.Fatalf("event id format: %v", m["id"])
	}

	// A fresh store reads index.json back.
	again := New(dir)
	list, err := again.ListThreads()
	if err != nil || len(list) != 1 || list[0].ContainerID != "ripple-"+th.ThreadID {
		t.Fatalf("reload: %v %+v", err, list)
	}
}
