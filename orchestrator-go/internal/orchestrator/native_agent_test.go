package orchestrator

import (
	"context"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"testing"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/config"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
)

// fakeChatModel is an OpenAI-compatible /chat/completions server that plays
// a scripted tool-using conversation: write a file, run a shell command,
// then answer.
func fakeChatModel(t *testing.T) (*httptest.Server, *[]string) {
	var mu sync.Mutex
	var auth []string
	steps := []string{
		`{"choices":[{"delta":{"tool_calls":[{"index":0,"id":"c1","function":{"name":"write","arguments":"{\"path\":\"notes/plan.md\",\"content\":\"ship it\"}"}}]},"finish_reason":"tool_calls"}]}`,
		`{"choices":[{"delta":{"tool_calls":[{"index":0,"id":"c2","function":{"name":"shell","arguments":"{\"command\":\"touch built.flag\"}"}}]},"finish_reason":"tool_calls"}]}`,
		`{"choices":[{"delta":{"content":"Wrote notes/plan.md and built."},"finish_reason":"stop"}]}`,
	}
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.URL.Path != "/v1/chat/completions" {
			http.NotFound(w, r)
			return
		}
		var body struct {
			Messages []map[string]any `json:"messages"`
			Tools    []any            `json:"tools"`
		}
		_ = json.NewDecoder(r.Body).Decode(&body)
		mu.Lock()
		auth = append(auth, r.Header.Get("Authorization"))
		mu.Unlock()
		// Step index = number of tool results already in the transcript.
		n := 0
		for _, m := range body.Messages {
			if m["role"] == "tool" {
				n++
			}
		}
		if n >= len(steps) || len(body.Tools) == 0 {
			http.Error(w, "unexpected request", 500)
			return
		}
		w.Header().Set("Content-Type", "text/event-stream")
		fmt.Fprintf(w, "data: %s\n\ndata: {\"choices\":[],\"usage\":{\"prompt_tokens\":100,\"completion_tokens\":10}}\n\ndata: [DONE]\n\n", steps[n])
	}))
	t.Cleanup(srv.Close)
	return srv, &auth
}

func TestNativeAgentEndToEndOverHTTP(t *testing.T) {
	model, auth := fakeChatModel(t)
	port := 0
	home := t.TempDir()
	d, err := Start(Options{Port: &port, BaseDir: home, Token: "tok", AgentSecrets: &config.MemorySecrets{}})
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() {
		ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
		defer cancel()
		_ = d.Stop(ctx)
	})

	// The native agent is the default provider; Claude Code is not offered.
	_, body := call(t, d, "GET", "/providers/auth", "")
	if !strings.Contains(body, `"provider":"ripple"`) || strings.Contains(body, "claude") {
		t.Fatalf("providers: %s", body)
	}

	// Configure an OpenAI-compatible endpoint with a key and make it default.
	code, body := call(t, d, "POST", "/agent/profiles",
		`{"id":"test","kind":"openai-compatible","baseUrl":"`+model.URL+`/v1","model":"fake-1","apiKey":"sk-test-123"}`)
	if code != 200 || strings.Contains(body, "sk-test-123") {
		t.Fatalf("%d %s", code, body)
	}
	if code, body := call(t, d, "POST", "/agent/profiles/test/default", ""); code != 200 {
		t.Fatalf("%d %s", code, body)
	}

	repo := t.TempDir()
	code, body = call(t, d, "POST", "/threads", `{"title":"Native","repoPath":"`+repo+`"}`)
	if code != 201 {
		t.Fatalf("%d %s", code, body)
	}
	var created struct{ Thread types.ThreadMetadata }
	_ = json.Unmarshal([]byte(body), &created)
	id := created.Thread.ThreadID
	if created.Thread.Provider != types.ProviderRipple {
		t.Fatalf("default provider %q", created.Thread.Provider)
	}
	if code, body := call(t, d, "POST", "/threads/"+id+"/turns", `{"prompt":"write the plan and build"}`); code != 202 {
		t.Fatalf("%d %s", code, body)
	}

	// The shell command needs approval in the default ask-exec mode.
	evs := waitEvents(t, d, id, func(e []types.AgentEvent) bool {
		return len(e) > 0 && e[len(e)-1].Type == types.EventApprovalRequired
	})
	apr := evs[len(evs)-1]
	if apr.ToolName != "shell" || apr.RiskTier != 2 || !strings.Contains(apr.Action, "touch built.flag") {
		t.Fatalf("approval event %+v", apr)
	}
	if code, body := call(t, d, "POST", "/approvals/"+apr.ApprovalID, `{"approved":true}`); code != 200 {
		t.Fatalf("approve: %d %s", code, body)
	}

	evs = waitEvents(t, d, id, func(e []types.AgentEvent) bool {
		return len(e) > 0 && e[len(e)-1].Type == types.EventTurnCompleted
	})
	done := evs[len(evs)-1]
	if done.Error != "" || done.Usage == nil || done.Usage.InputTokens != 300 || done.Usage.OutputTokens != 30 {
		t.Fatalf("turn.completed %+v usage=%+v", done, done.Usage)
	}
	var seq []string
	for _, e := range evs {
		seq = append(seq, string(e.Type))
		if e.Type != types.EventTurnStart && (e.ParentID == nil) {
			t.Fatalf("event chain broken at %s", e.Type)
		}
	}
	want := "turn.start,tool.call,tool.result,tool.call,tool.approval_required,tool.result,message.delta,turn.completed"
	if strings.Join(seq, ",") != want {
		t.Fatalf("events\n got %s\nwant %s", strings.Join(seq, ","), want)
	}
	if b, _ := os.ReadFile(filepath.Join(repo, "notes", "plan.md")); string(b) != "ship it" {
		t.Fatalf("plan.md = %q", b)
	}
	if _, err := os.Stat(filepath.Join(repo, "built.flag")); err != nil {
		t.Fatal("approved shell command did not run")
	}
	for _, a := range *auth {
		if a != "Bearer sk-test-123" {
			t.Fatalf("model auth header %q", a)
		}
	}

	// Nothing secret reached the thread log, the session transcript or agent.json.
	if _, err := os.Stat(filepath.Join(home, "sessions")); err != nil {
		t.Fatal("session transcript not persisted")
	}
	_ = filepath.Walk(home, func(p string, info os.FileInfo, err error) error {
		if err != nil || info.IsDir() {
			return nil
		}
		f, _ := os.Open(p)
		defer f.Close()
		b, _ := io.ReadAll(f)
		if strings.Contains(string(b), "sk-test-123") {
			t.Errorf("secret leaked into %s", p)
		}
		return nil
	})
}
