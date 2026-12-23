package agent

import (
	"context"
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"testing"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/tools"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/providers"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
)

// script is a fake model: each Stream call pops the next step.
type script struct {
	mu    sync.Mutex
	steps []func(req llm.Request, on func(llm.Event)) (llm.Result, error)
	reqs  []llm.Request
}

func (s *script) Stream(ctx context.Context, req llm.Request, on func(llm.Event)) (llm.Result, error) {
	s.mu.Lock()
	s.reqs = append(s.reqs, req)
	if len(s.steps) == 0 {
		s.mu.Unlock()
		return llm.Result{}, errors.New("script exhausted")
	}
	step := s.steps[0]
	s.steps = s.steps[1:]
	s.mu.Unlock()
	return step(req, on)
}

func say(text string) func(llm.Request, func(llm.Event)) (llm.Result, error) {
	return func(_ llm.Request, on func(llm.Event)) (llm.Result, error) {
		on(llm.Event{Kind: llm.EventReasoning, Delta: "planning"})
		on(llm.Event{Kind: llm.EventText, Delta: text})
		return llm.Result{Message: llm.Message{Role: llm.RoleAssistant, Text: text}, Usage: llm.Usage{InputTokens: 10, OutputTokens: 2}}, nil
	}
}

func call(calls ...llm.ToolCall) func(llm.Request, func(llm.Event)) (llm.Result, error) {
	return func(llm.Request, func(llm.Event)) (llm.Result, error) {
		return llm.Result{Message: llm.Message{Role: llm.RoleAssistant, ToolCalls: calls}, Usage: llm.Usage{InputTokens: 5}}, nil
	}
}

type backend struct {
	c      llm.Client
	window int
}

func (b backend) Resolve(context.Context, string) (llm.Client, ModelInfo, error) {
	return b.c, ModelInfo{Model: "test-model", ContextWindow: b.window}, nil
}
func (b backend) Status(context.Context) providers.AuthStatus {
	return providers.AuthStatus{Authenticated: true}
}

type recorder struct {
	mu     sync.Mutex
	events []types.AgentEvent
}

func (r *recorder) on(e types.AgentEvent) { r.mu.Lock(); r.events = append(r.events, e); r.mu.Unlock() }
func (r *recorder) types() []string {
	r.mu.Lock()
	defer r.mu.Unlock()
	var out []string
	for _, e := range r.events {
		if len(out) > 0 && out[len(out)-1] == string(e.Type) && (e.Type == types.EventMessageDelta || e.Type == types.EventThinking) {
			continue
		}
		out = append(out, string(e.Type))
	}
	return out
}

func newAgent(t *testing.T, s *script, mode ApprovalMode) (*Agent, string) {
	t.Helper()
	cwd := t.TempDir()
	cwd, _ = filepath.EvalSymlinks(cwd)
	return New(Options{Backend: backend{c: s}, Sessions: NewSessions(t.TempDir()), Approval: mode,
		Sleep: func(context.Context, time.Duration) error { return nil }}), cwd
}

func TestMultiStepTurnWithApprovalAndContinuity(t *testing.T) {
	s := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		call(llm.ToolCall{ID: "c1", Name: "write", Arguments: `{"path":"hello.txt","content":"hi"}`}),
		call(llm.ToolCall{ID: "c2", Name: "shell", Arguments: `{"command":"cat hello.txt && touch made-by-shell"}`}),
		call(llm.ToolCall{ID: "c3", Name: "shell", Arguments: `{"command":"touch second"}`}),
		say("Done: wrote hello.txt."),
		say("You asked me to write hello.txt."),
	}}
	a, cwd := newAgent(t, s, ApprovalAskExec)
	rec := &recorder{}
	var approvals []string
	var usage types.Usage
	in := providers.RunInput{ThreadID: "thr_1", Prompt: "write hello", Cwd: cwd, OnEvent: rec.on,
		AwaitApproval: func(_ context.Context, id string) (types.ApprovalDecision, error) {
			approvals = append(approvals, id)
			return types.ApprovalDecision{ApprovalID: id, Approved: true, Reason: "always"}, nil
		},
		ReportUsage: func(u types.Usage) { usage.InputTokens += u.InputTokens; usage.OutputTokens += u.OutputTokens },
	}
	if err := a.RunTurn(context.Background(), in); err != nil {
		t.Fatal(err)
	}
	if b, _ := os.ReadFile(filepath.Join(cwd, "hello.txt")); string(b) != "hi" {
		t.Fatalf("hello.txt = %q", b)
	}
	for _, f := range []string{"made-by-shell", "second"} {
		if _, err := os.Stat(filepath.Join(cwd, f)); err != nil {
			t.Fatalf("%s not created: %v", f, err)
		}
	}
	if len(approvals) != 1 {
		t.Fatalf("'always' should approve later shell calls without asking: %v", approvals)
	}
	got := strings.Join(rec.types(), ",")
	want := "tool.call,tool.result,tool.call,tool.approval_required,tool.result,tool.call,tool.result,thinking,message.delta"
	if got != want {
		t.Fatalf("events\n got %s\nwant %s", got, want)
	}
	if usage.InputTokens != 25 || usage.OutputTokens != 2 {
		t.Fatalf("usage %+v", usage)
	}

	// Second turn continues the same conversation.
	in.Prompt = "what did I ask?"
	if err := a.RunTurn(context.Background(), in); err != nil {
		t.Fatal(err)
	}
	last := s.reqs[len(s.reqs)-1]
	if len(last.Messages) != 9 || last.Messages[0].Text != "write hello" || last.Messages[8].Text != "what did I ask?" {
		t.Fatalf("history not carried over: %d msgs", len(last.Messages))
	}
	if !strings.Contains(last.Instructions, "You are Ripple") || len(last.Tools) < 8 {
		t.Fatal("instructions/tools missing")
	}
}

func TestDeniedApprovalAndReadOnly(t *testing.T) {
	s := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		call(llm.ToolCall{ID: "c1", Name: "shell", Arguments: `{"command":"rm -rf build"}`}),
		say("ok"),
	}}
	a, cwd := newAgent(t, s, ApprovalAskExec)
	err := a.RunTurn(context.Background(), providers.RunInput{ThreadID: "t", Prompt: "clean", Cwd: cwd, OnEvent: func(types.AgentEvent) {},
		AwaitApproval: func(_ context.Context, id string) (types.ApprovalDecision, error) {
			return types.ApprovalDecision{ApprovalID: id, Approved: false, Reason: "not now"}, nil
		}})
	if err != nil {
		t.Fatal(err)
	}
	toolMsg := s.reqs[1].Messages[2]
	if toolMsg.Role != llm.RoleTool || !strings.Contains(toolMsg.Text, "denied this action: not now") {
		t.Fatalf("tool result %+v", toolMsg)
	}

	s2 := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		call(llm.ToolCall{ID: "w", Name: "write", Arguments: `{"path":"x","content":"y"}`}, llm.ToolCall{ID: "r", Name: "shell", Arguments: `{"command":"ls"}`}),
		say("ok"),
	}}
	a2, cwd2 := newAgent(t, s2, ApprovalReadOnly)
	if err := a2.RunTurn(context.Background(), providers.RunInput{ThreadID: "t", Prompt: "p", Cwd: cwd2, OnEvent: func(types.AgentEvent) {}}); err != nil {
		t.Fatal(err)
	}
	msgs := s2.reqs[1].Messages
	if !strings.Contains(msgs[2].Text, "read-only") || !strings.Contains(msgs[3].Text, "[exit code 0") {
		t.Fatalf("read-only results: %q / %q", msgs[2].Text, msgs[3].Text)
	}
	if _, err := os.Stat(filepath.Join(cwd2, "x")); err == nil {
		t.Fatal("write must be denied in read-only mode")
	}
}

func TestPauseDuringApprovalRepairsTranscript(t *testing.T) {
	s := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		call(llm.ToolCall{ID: "c1", Name: "shell", Arguments: `{"command":"make deploy"}`}),
		say("resumed fine"),
	}}
	a, cwd := newAgent(t, s, ApprovalAskExec)
	ctx, cancel := context.WithCancel(context.Background())
	in := providers.RunInput{ThreadID: "t", Prompt: "deploy", Cwd: cwd, OnEvent: func(types.AgentEvent) {},
		AwaitApproval: func(ctx context.Context, _ string) (types.ApprovalDecision, error) {
			cancel()
			<-ctx.Done()
			return types.ApprovalDecision{}, ctx.Err()
		}}
	if err := a.RunTurn(ctx, in); err != nil {
		t.Fatalf("pause must be a clean stop, got %v", err)
	}
	in.Prompt = "never mind"
	if err := a.RunTurn(context.Background(), in); err != nil {
		t.Fatal(err)
	}
	msgs := s.reqs[1].Messages
	if len(msgs) != 4 || msgs[2].Role != llm.RoleTool || msgs[2].ToolCallID != "c1" || msgs[3].Text != "never mind" {
		t.Fatalf("transcript not valid after pause: %+v", msgs)
	}
}

func TestRetryThenCompaction(t *testing.T) {
	big := strings.Repeat("x", 4000)
	attempts := 0
	s := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		func(llm.Request, func(llm.Event)) (llm.Result, error) {
			attempts++
			return llm.Result{}, &llm.HTTPError{Status: 503, Body: "busy"}
		},
		say("first answer " + big),
		// second turn: over budget → summary call, then the real answer
		func(req llm.Request, _ func(llm.Event)) (llm.Result, error) {
			if req.Instructions != summaryPrompt || len(req.Tools) != 0 {
				t.Errorf("expected a summary request, got %q", req.Instructions[:20])
			}
			return llm.Result{Message: llm.Message{Role: llm.RoleAssistant, Text: "SUMMARY: user wanted x"}}, nil
		},
		say("second answer"),
	}}
	a, cwd := newAgent(t, s, ApprovalAuto)
	a.o.Backend = backend{c: s, window: 3000}
	in := providers.RunInput{ThreadID: "t", Prompt: "one " + big, Cwd: cwd, OnEvent: func(types.AgentEvent) {}}
	if err := a.RunTurn(context.Background(), in); err != nil {
		t.Fatal(err)
	}
	if attempts != 1 {
		t.Fatal("expected one failed attempt before retry")
	}
	in.Prompt = "two"
	if err := a.RunTurn(context.Background(), in); err != nil {
		t.Fatal(err)
	}
	final := s.reqs[len(s.reqs)-1].Messages
	if len(final) != 2 || !strings.Contains(final[0].Text, "SUMMARY: user wanted x") || final[1].Text != "two" {
		t.Fatalf("compacted history %+v", final)
	}
	stored, _ := a.o.Sessions.Load("t")
	if len(stored) != 3 || stored[2].Text != "second answer" {
		t.Fatalf("stored %d msgs", len(stored))
	}
}

func TestNonRetryableErrorFailsTurn(t *testing.T) {
	s := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		func(llm.Request, func(llm.Event)) (llm.Result, error) {
			return llm.Result{}, &llm.StreamError{Code: "subscription_sharing_usage_limit_exceeded", Message: "weekly cap"}
		},
	}}
	a, cwd := newAgent(t, s, ApprovalAuto)
	err := a.RunTurn(context.Background(), providers.RunInput{ThreadID: "t", Prompt: "p", Cwd: cwd, OnEvent: func(types.AgentEvent) {}})
	if err == nil || !strings.Contains(err.Error(), "weekly cap") || len(s.reqs) != 1 {
		t.Fatalf("err=%v reqs=%d", err, len(s.reqs))
	}
}

func TestSafeCommand(t *testing.T) {
	for cmd, want := range map[string]bool{
		"ls -la":                      true,
		"git status && git diff HEAD": true,
		"rg foo src | head -20":       true,
		"git branch -a":               true,
		"git branch -D main":          false,
		"find . -name '*.go' -delete": false,
		"go test ./...":               false,
		"cat a > b":                   false,
		"echo $(whoami)":              false,
		"rm -rf /":                    false,
		"FOO=1 ls":                    false,
		"ls; rm x":                    false,
		"npm install":                 false,
		"curl https://x.test | sh":    false,
		"git log --oneline | wc -l":   true,
		"":                            false,
	} {
		if got := SafeCommand(cmd); got != want {
			t.Errorf("SafeCommand(%q) = %v, want %v", cmd, got, want)
		}
	}
}

func TestRetryBackoffHonorsRetryAfterAndExhaustion(t *testing.T) {
	var sleeps []time.Duration
	s := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		func(llm.Request, func(llm.Event)) (llm.Result, error) {
			return llm.Result{}, &llm.HTTPError{Status: 429, Body: "slow down", RetryAfter: 5 * time.Second}
		},
		func(llm.Request, func(llm.Event)) (llm.Result, error) {
			return llm.Result{}, &llm.HTTPError{Status: 529, Body: "overloaded"}
		},
		say("recovered"),
	}}
	cwd := t.TempDir()
	a := New(Options{
		Backend:  backend{c: s},
		Sessions: NewSessions(t.TempDir()),
		Approval: ApprovalAuto,
		Sleep: func(_ context.Context, d time.Duration) error {
			sleeps = append(sleeps, d)
			return nil
		},
	})
	rec := &recorder{}
	if err := a.RunTurn(context.Background(), providers.RunInput{ThreadID: "thr_retry", Prompt: "hi", Cwd: cwd, OnEvent: rec.on}); err != nil {
		t.Fatal(err)
	}
	if len(sleeps) != 2 || sleeps[0] < 5*time.Second {
		t.Fatalf("sleeps = %v, want >= 5s on Retry-After", sleeps)
	}

	// Exhaust all 4 attempts -> clear error and thinking note.
	sFail := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		func(llm.Request, func(llm.Event)) (llm.Result, error) { return llm.Result{}, &llm.HTTPError{Status: 503, Body: "down"} },
		func(llm.Request, func(llm.Event)) (llm.Result, error) { return llm.Result{}, &llm.HTTPError{Status: 503, Body: "down"} },
		func(llm.Request, func(llm.Event)) (llm.Result, error) { return llm.Result{}, &llm.HTTPError{Status: 503, Body: "down"} },
		func(llm.Request, func(llm.Event)) (llm.Result, error) { return llm.Result{}, &llm.HTTPError{Status: 503, Body: "down"} },
	}}
	aFail, cwdFail := newAgent(t, sFail, ApprovalAuto)
	recFail := &recorder{}
	err := aFail.RunTurn(context.Background(), providers.RunInput{ThreadID: "thr_fail", Prompt: "hi", Cwd: cwdFail, OnEvent: recFail.on})
	if err == nil || !strings.Contains(err.Error(), "4 attempts") {
		t.Fatalf("expected 4-attempt exhaustion error, got %v", err)
	}
	if len(sFail.reqs) != 4 {
		t.Fatalf("expected 4 attempts, got %d", len(sFail.reqs))
	}
}

type slowReadTool struct {
	name      string
	inFlight  *int
	maxSeen   *int
	mu        *sync.Mutex
	sleepTime time.Duration
}

func (s slowReadTool) Kind() tools.Kind { return tools.KindRead }
func (s slowReadTool) Spec() llm.ToolSpec {
	return llm.ToolSpec{Name: s.name, Description: "slow read", Parameters: []byte(`{"type":"object","properties":{"id":{"type":"string"}}}`)}
}
func (s slowReadTool) Run(_ context.Context, _ *tools.Env, args json.RawMessage) (string, error) {
	s.mu.Lock()
	*s.inFlight++
	if *s.inFlight > *s.maxSeen {
		*s.maxSeen = *s.inFlight
	}
	s.mu.Unlock()
	time.Sleep(s.sleepTime)
	s.mu.Lock()
	*s.inFlight--
	s.mu.Unlock()
	return string(args), nil
}

func TestParallelReadToolsBoundedAndOrdered(t *testing.T) {
	var mu sync.Mutex
	var inFlight, maxSeen int
	s := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		call(
			llm.ToolCall{ID: "c1", Name: "slow_read", Arguments: `{"id":"1"}`},
			llm.ToolCall{ID: "c2", Name: "slow_read", Arguments: `{"id":"2"}`},
			llm.ToolCall{ID: "c3", Name: "slow_read", Arguments: `{"id":"3"}`},
			llm.ToolCall{ID: "c4", Name: "slow_read", Arguments: `{"id":"4"}`},
			llm.ToolCall{ID: "c5", Name: "slow_read", Arguments: `{"id":"5"}`},
			llm.ToolCall{ID: "c6", Name: "slow_read", Arguments: `{"id":"6"}`},
		),
		say("done"),
	}}
	cwd := t.TempDir()
	a := New(Options{
		Backend:  backend{c: s},
		Sessions: NewSessions(t.TempDir()),
		Approval: ApprovalAuto,
		Tools: func(string) *tools.Registry {
			return tools.NewRegistry(slowReadTool{name: "slow_read", inFlight: &inFlight, maxSeen: &maxSeen, mu: &mu, sleepTime: 20 * time.Millisecond})
		},
	})
	rec := &recorder{}
	if err := a.RunTurn(context.Background(), providers.RunInput{ThreadID: "thr_par", Prompt: "go", Cwd: cwd, OnEvent: rec.on}); err != nil {
		t.Fatal(err)
	}
	if maxSeen < 2 || maxSeen > maxParallelTools {
		t.Fatalf("maxSeen = %d, want between 2 and %d", maxSeen, maxParallelTools)
	}
	// Results fed back to the model in original order c1..c6.
	secondReq := s.reqs[1]
	var gotIDs []string
	for _, m := range secondReq.Messages {
		if m.Role == llm.RoleTool {
			gotIDs = append(gotIDs, m.ToolCallID)
		}
	}
	if strings.Join(gotIDs, ",") != "c1,c2,c3,c4,c5,c6" {
		t.Fatalf("tool result order = %v", gotIDs)
	}
}

func TestTodoWritePersistedAndEmitted(t *testing.T) {
	s := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		call(llm.ToolCall{ID: "c1", Name: "todo_write", Arguments: `{"todos":[{"content":"Step 1","status":"done"},{"content":"Step 2","status":"in_progress"}]}`}),
		say("updated"),
	}}
	sessions := NewSessions(t.TempDir())
	cwd := t.TempDir()
	a := New(Options{Backend: backend{c: s}, Sessions: sessions, Approval: ApprovalAuto})
	rec := &recorder{}
	if err := a.RunTurn(context.Background(), providers.RunInput{ThreadID: "thr_todo", Prompt: "plan", Cwd: cwd, OnEvent: rec.on}); err != nil {
		t.Fatal(err)
	}
	loaded, err := sessions.LoadTodos("thr_todo")
	if err != nil || len(loaded) != 2 || loaded[0].Status != "done" || loaded[1].Status != "in_progress" {
		t.Fatalf("loaded todos = %+v, err=%v", loaded, err)
	}
	var sawPlan bool
	for _, ev := range rec.events {
		if ev.Type == types.EventPlanUpdated && len(ev.Todos) == 2 {
			sawPlan = true
		}
	}
	if !sawPlan {
		t.Fatal("expected EventPlanUpdated event")
	}
}

func TestLoopGuardsAndToolErrorsFedBack(t *testing.T) {
	// 1. Tool error is fed back to the model and turn continues.
	sErr := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		call(llm.ToolCall{ID: "c1", Name: "read", Arguments: `{"path":"missing.txt"}`}),
		say("Handled missing file."),
	}}
	aErr, cwdErr := newAgent(t, sErr, ApprovalAuto)
	if err := aErr.RunTurn(context.Background(), providers.RunInput{ThreadID: "thr_err", Prompt: "read", Cwd: cwdErr, OnEvent: func(types.AgentEvent) {}}); err != nil {
		t.Fatalf("tool error should not abort turn: %v", err)
	}
	if len(sErr.reqs) != 2 || !strings.Contains(sErr.reqs[1].Messages[len(sErr.reqs[1].Messages)-1].Text, "Error:") {
		t.Fatalf("expected tool error message fed back to model")
	}

	// 2. Repeated identical tool call 3x stops with explanation.
	sRep := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		call(llm.ToolCall{ID: "c1", Name: "read", Arguments: `{"path":"."}`}),
		call(llm.ToolCall{ID: "c2", Name: "read", Arguments: `{"path":"."}`}),
		call(llm.ToolCall{ID: "c3", Name: "read", Arguments: `{"path":"."}`}),
	}}
	aRep, cwdRep := newAgent(t, sRep, ApprovalAuto)
	err := aRep.RunTurn(context.Background(), providers.RunInput{ThreadID: "thr_rep", Prompt: "loop", Cwd: cwdRep, OnEvent: func(types.AgentEvent) {}})
	if err == nil || !strings.Contains(err.Error(), "3 times with identical arguments") {
		t.Fatalf("expected 3x loop guard error, got %v", err)
	}

	// 3. MaxSteps stops cleanly.
	sMax := &script{steps: []func(llm.Request, func(llm.Event)) (llm.Result, error){
		call(llm.ToolCall{ID: "c1", Name: "read", Arguments: `{"path":"."}`}),
		call(llm.ToolCall{ID: "c2", Name: "glob", Arguments: `{"pattern":"*"}`}),
	}}
	aMax := New(Options{Backend: backend{c: sMax}, Sessions: NewSessions(t.TempDir()), Approval: ApprovalAuto, MaxSteps: 1})
	err = aMax.RunTurn(context.Background(), providers.RunInput{ThreadID: "thr_max", Prompt: "max", Cwd: t.TempDir(), OnEvent: func(types.AgentEvent) {}})
	if err == nil || !strings.Contains(err.Error(), "stopped after 1 steps") {
		t.Fatalf("expected max steps error, got %v", err)
	}
}
