package providers

import (
	"context"
	"os"
	"path/filepath"
	"reflect"
	"strings"
	"testing"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
)

func TestParseLine(t *testing.T) {
	parent := types.Ptr("evt_1")
	cases := []struct {
		line  string
		ok    bool
		typ   types.EventType
		delta string
	}{
		{"", false, "", ""},
		{"   ", false, "", ""},
		{`{"type":"thinking","delta":"hmm"}`, true, types.EventThinking, "hmm"},
		{`{"text":"hello"}`, true, types.EventMessageDelta, "hello"},
		{`{"content":"c"}`, true, types.EventMessageDelta, "c"},
		{`{"type":"system"}`, true, types.EventMessageDelta, "{\"type\":\"system\"}\n"},
		{`{broken`, true, types.EventMessageDelta, "{broken\n"},
		{"plain text", true, types.EventMessageDelta, "plain text\n"},
	}
	for _, c := range cases {
		e, ok := ParseLine(c.line, "thr", parent)
		if ok != c.ok {
			t.Fatalf("%q: ok=%v", c.line, ok)
		}
		if !ok {
			continue
		}
		if e.Type != c.typ || *e.Delta != c.delta || e.ParentID != parent || e.ThreadID != "thr" {
			t.Fatalf("%q: got %+v delta=%q", c.line, e, *e.Delta)
		}
	}
}

func TestBuildArgs(t *testing.T) {
	in := RunInput{Prompt: "fix it", Model: "m", SystemContext: "ctx"}
	if got := NewOpenCode().Args(in); !reflect.DeepEqual(got, []string{"run", "fix it", "--model", "m"}) {
		t.Fatal(got)
	}
	if got := NewCodex().Args(RunInput{Prompt: "p"}); !reflect.DeepEqual(got, []string{"exec", "p"}) {
		t.Fatal(got)
	}
	if got := NewAntigravity().Args(in); !reflect.DeepEqual(got, []string{"--prompt", "fix it", "--model", "m"}) {
		t.Fatal(got)
	}
	r := NewRegistry()
	var ids []types.ProviderID
	for _, a := range r.List() {
		ids = append(ids, a.ID())
	}
	if !reflect.DeepEqual(ids, []types.ProviderID{"codex", "opencode", "antigravity"}) {
		t.Fatal(ids)
	}
	if _, err := r.Get("nope"); err == nil || err.Error() != "Unknown provider: nope" {
		t.Fatal(err)
	}
	if len(r.CheckAllAuth(context.Background())) != 3 {
		t.Fatal("expected 3 auth statuses")
	}
}

// fakeCLI writes an executable script and returns an adapter running it.
func fakeCLI(t *testing.T, script string) *CLIAdapter {
	t.Helper()
	dir := t.TempDir()
	bin := filepath.Join(dir, "fake-agent")
	if err := os.WriteFile(bin, []byte("#!/bin/sh\n"+script), 0o755); err != nil {
		t.Fatal(err)
	}
	return &CLIAdapter{id: "codex", displayName: "Fake", binary: bin, buildArgs: func(RunInput) []string { return nil }}
}

func TestRunTurnStreamsAndReportsExitCode(t *testing.T) {
	a := fakeCLI(t, `echo '{"type":"thinking","text":"plan"}'; echo warn >&2; printf 'tail-no-newline'; exit 3`)
	var got []types.AgentEvent
	err := a.RunTurn(context.Background(), RunInput{ThreadID: "thr", Cwd: t.TempDir(), OnEvent: func(e types.AgentEvent) { got = append(got, e) }})
	if err == nil || err.Error() != "Fake exited with code 3" {
		t.Fatalf("err = %v", err)
	}
	var deltas []string
	for _, e := range got {
		deltas = append(deltas, string(e.Type)+":"+*e.Delta)
	}
	joined := strings.Join(deltas, "|")
	for _, want := range []string{"thinking:plan", "thinking:warn\n", "message.delta:tail-no-newline\n"} {
		if !strings.Contains(joined, want) {
			t.Fatalf("missing %q in %q", want, joined)
		}
	}
}

func TestRunTurnCancellationIsCleanStop(t *testing.T) {
	a := fakeCLI(t, `echo started; exec sleep 30`)
	ctx, cancel := context.WithCancel(context.Background())
	started := make(chan struct{}, 1)
	done := make(chan error, 1)
	go func() {
		done <- a.RunTurn(ctx, RunInput{Cwd: t.TempDir(), OnEvent: func(types.AgentEvent) {
			select {
			case started <- struct{}{}:
			default:
			}
		}})
	}()
	<-started
	cancel()
	select {
	case err := <-done:
		if err != nil {
			t.Fatalf("SIGTERM stop should be clean, got %v", err)
		}
	case <-time.After(5 * time.Second):
		t.Fatal("turn did not stop after cancel")
	}
}
