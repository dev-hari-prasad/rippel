package orchestrator

import (
	"context"
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/providers"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
)

// fakeAdapter streams two deltas, or blocks until cancelled when block is set.
type fakeAdapter struct {
	block bool
	got   chan providers.RunInput
}

func (f *fakeAdapter) ID() types.ProviderID { return types.ProviderCodex }
func (f *fakeAdapter) DisplayName() string  { return "Fake" }
func (f *fakeAdapter) CheckAuth(context.Context) providers.AuthStatus {
	return providers.AuthStatus{Provider: "codex"}
}
func (f *fakeAdapter) RunTurn(ctx context.Context, in providers.RunInput) error {
	f.got <- in
	if f.block {
		<-ctx.Done()
		return nil
	}
	in.OnEvent(types.AgentEvent{ThreadID: in.ThreadID, Type: types.EventThinking, Delta: types.Ptr("plan")})
	in.OnEvent(types.AgentEvent{ThreadID: in.ThreadID, Type: types.EventMessageDelta, Delta: types.Ptr("done")})
	return nil
}

func call(t *testing.T, d *Daemon, method, path, body string) (int, string) {
	t.Helper()
	req, _ := http.NewRequest(method, "http://127.0.0.1:"+strconv.Itoa(d.Info.Port)+path, strings.NewReader(body))
	req.Header.Set("Authorization", "Bearer "+d.Info.Token)
	res, err := http.DefaultClient.Do(req)
	if err != nil {
		t.Fatal(err)
	}
	defer res.Body.Close()
	b, _ := io.ReadAll(res.Body)
	return res.StatusCode, string(b)
}

func waitEvents(t *testing.T, d *Daemon, id string, pred func([]types.AgentEvent) bool) []types.AgentEvent {
	t.Helper()
	deadline := time.Now().Add(5 * time.Second)
	for time.Now().Before(deadline) {
		evs, err := d.Threads.GetEvents(id)
		if err == nil && pred(evs) {
			return evs
		}
		time.Sleep(20 * time.Millisecond)
	}
	evs, _ := d.Threads.GetEvents(id)
	t.Fatalf("condition not met; events: %+v", evs)
	return nil
}

func startDaemon(t *testing.T, a providers.Adapter) *Daemon {
	t.Helper()
	port := 0
	d, err := Start(Options{Port: &port, BaseDir: t.TempDir(), Token: "test-token", Providers: providers.NewRegistry(a)})
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() {
		ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
		defer cancel()
		_ = d.Stop(ctx)
	})
	return d
}

func TestEndToEndTurnWithSkillsMemoryAndCheckpoint(t *testing.T) {
	repo := t.TempDir()
	for _, args := range [][]string{{"init", "-q"}, {"config", "user.email", "t@r.l"}, {"config", "user.name", "T"}} {
		cmd := exec.Command("git", args...)
		cmd.Dir = repo
		if out, err := cmd.CombinedOutput(); err != nil {
			t.Fatalf("%v %s", err, out)
		}
	}
	_ = os.MkdirAll(filepath.Join(repo, ".ripple", "memory"), 0o755)
	_ = os.WriteFile(filepath.Join(repo, ".ripple", "memory", "rules.md"), []byte("Use tabs."), 0o644)

	a := &fakeAdapter{got: make(chan providers.RunInput, 1)}
	d := startDaemon(t, a)
	if d.Info.Token != "test-token" {
		t.Fatal("token option ignored")
	}

	code, body := call(t, d, "POST", "/threads", `{"title":"E2E","provider":"codex","repoPath":"`+repo+`"}`)
	if code != 201 {
		t.Fatalf("%d %s", code, body)
	}
	var created struct{ Thread types.ThreadMetadata }
	_ = json.Unmarshal([]byte(body), &created)
	id := created.Thread.ThreadID

	if code, body := call(t, d, "POST", "/threads/"+id+"/turns", `{"prompt":"/qa-staging smoke it"}`); code != 202 {
		t.Fatalf("%d %s", code, body)
	}
	in := <-a.got
	if !strings.HasPrefix(in.Prompt, "[Skill: /qa-staging]") || !strings.Contains(in.SystemContext, "Use tabs.") || in.Cwd != repo {
		t.Fatalf("run input %+v", in)
	}

	evs := waitEvents(t, d, id, func(e []types.AgentEvent) bool {
		return len(e) == 4 && e[3].Type == types.EventTurnCompleted
	})
	if evs[0].Type != types.EventTurnStart || evs[0].ParentID != nil || evs[0].CheckpointID == "" {
		t.Fatalf("turn.start %+v", evs[0])
	}
	for i := 1; i < len(evs); i++ {
		if evs[i].ParentID == nil || *evs[i].ParentID != evs[i-1].ID {
			t.Fatalf("event %d not chained to previous: %+v", i, evs[i])
		}
	}
	if evs[3].DiffSummary == "" || evs[3].Error != "" {
		t.Fatalf("turn.completed %+v", evs[3])
	}

	// Rolling back to the pre-turn checkpoint works through the API.
	code, body = call(t, d, "POST", "/threads/"+id+"/rollback", `{"checkpointId":"`+evs[0].CheckpointID+`"}`)
	if code != 200 || !strings.Contains(body, evs[0].CheckpointID) {
		t.Fatalf("rollback %d %s", code, body)
	}
}

func TestPauseCancelsRunningTurn(t *testing.T) {
	a := &fakeAdapter{block: true, got: make(chan providers.RunInput, 1)}
	d := startDaemon(t, a)
	_, body := call(t, d, "POST", "/threads", `{"provider":"codex","repoPath":"`+t.TempDir()+`"}`)
	var created struct{ Thread types.ThreadMetadata }
	_ = json.Unmarshal([]byte(body), &created)
	id := created.Thread.ThreadID

	call(t, d, "POST", "/threads/"+id+"/turns", `{"prompt":"long"}`)
	<-a.got
	if code, _ := call(t, d, "POST", "/threads/"+id+"/pause", ""); code != 200 {
		t.Fatal("pause failed")
	}
	evs := waitEvents(t, d, id, func(e []types.AgentEvent) bool {
		return len(e) > 0 && e[len(e)-1].Type == types.EventTurnCompleted
	})
	if last := evs[len(evs)-1]; last.Error != "" || last.DiffSummary != "Diff unavailable" {
		t.Fatalf("paused turn should complete cleanly: %+v", last)
	}
}

func TestUnknownThreadAndBadPortEnv(t *testing.T) {
	d := startDaemon(t, &fakeAdapter{got: make(chan providers.RunInput, 1)})
	if code, _ := call(t, d, "POST", "/threads/thr_nope/turns", `{"prompt":"x"}`); code != 202 {
		t.Fatal("turns must accept asynchronously even for unknown threads")
	}
	t.Setenv("RIPPLE_ORCHESTRATOR_PORT", "abc")
	if _, err := PortFromEnv(); err == nil {
		t.Fatal("invalid port env must error")
	}
	t.Setenv("RIPPLE_ORCHESTRATOR_PORT", "")
	if p, err := PortFromEnv(); err != nil || p != DefaultPort {
		t.Fatalf("default port %d %v", p, err)
	}
	if _, err := Start(Options{Port: &d.Info.Port, BaseDir: t.TempDir()}); err == nil {
		t.Fatal("binding an in-use port must fail")
	} else if !strings.Contains(err.Error(), "listen") {
		t.Fatalf("unexpected error %v", errors.Unwrap(err))
	}
}
