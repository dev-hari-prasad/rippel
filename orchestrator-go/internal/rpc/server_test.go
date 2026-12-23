package rpc

import (
	"context"
	"encoding/json"
	"io"
	"net/http"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
	"time"

	"github.com/coder/websocket"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/providers"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/skills"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/threads"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/vault"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/worktree"
)

type harness struct {
	t     *testing.T
	srv   *Server
	base  string
	token string
}

func newHarness(t *testing.T, mutate func(*Options)) *harness {
	t.Helper()
	dir := t.TempDir()
	o := Options{
		Port:      0,
		Threads:   threads.New(dir),
		Worktrees: worktree.New(0, 0),
		Vault:     vault.NewStore(vault.StoreOptions{PolicyPath: filepath.Join(dir, "blink-policies.json"), Backend: vault.NewMemoryBackend()}),
		Providers: providers.NewRegistry(),
		Skills:    skills.NewRunner(filepath.Join(dir, "skills")),
	}
	if mutate != nil {
		mutate(&o)
	}
	s := New(o)
	info, err := s.Start()
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() {
		ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
		defer cancel()
		_ = s.Stop(ctx)
	})
	return &harness{t: t, srv: s, base: "http://127.0.0.1:" + strconv.Itoa(info.Port), token: info.Token}
}

func (h *harness) do(method, path, body string, auth bool) (int, string, http.Header) {
	h.t.Helper()
	var r io.Reader
	if body != "" {
		r = strings.NewReader(body)
	}
	req, _ := http.NewRequest(method, h.base+path, r)
	req.Header.Set("Content-Type", "application/json")
	if auth {
		req.Header.Set("Authorization", "Bearer "+h.token)
	}
	res, err := http.DefaultClient.Do(req)
	if err != nil {
		h.t.Fatal(err)
	}
	defer res.Body.Close()
	b, _ := io.ReadAll(res.Body)
	return res.StatusCode, string(b), res.Header
}

// Port of "enforces auth and exposes metadata-only Vault, Providers, and Skills RPCs".
func TestAuthVaultProvidersSkills(t *testing.T) {
	h := newHarness(t, nil)
	if len(h.token) != 32 {
		t.Fatalf("default token should be 24 random bytes base64url (32 chars), got %d", len(h.token))
	}

	if code, body, _ := h.do("GET", "/health", "", false); code != 401 || body != `{"error":"Unauthorized"}` {
		t.Fatalf("unauth: %d %s", code, body)
	}
	if code, body, _ := h.do("GET", "/health", "", true); code != 200 || body != `{"ok":true,"port":`+strconv.Itoa(h.srv.Port())+`}` {
		t.Fatalf("health: %d %s", code, body)
	}
	if code, _, _ := h.do("POST", "/vault/unlock", "", true); code != 200 {
		t.Fatalf("unlock: %d", code)
	}
	code, body, _ := h.do("POST", "/vault/items", `{"type":"login","label":"GitHub","allowedOrigin":"https://github.com","secret":{"username":"santa24","password":"UltraSecretValue!1"}}`, true)
	if code != 201 || strings.Contains(body, "UltraSecretValue!1") {
		t.Fatalf("add: %d %s", code, body)
	}

	code, body, _ = h.do("GET", "/vault/items", "", true)
	if code != 200 || !strings.Contains(body, "GitHub") || strings.Contains(body, "UltraSecretValue!1") {
		t.Fatalf("list: %d %s", code, body)
	}
	var parsed struct {
		Unlocked bool                 `json:"unlocked"`
		Items    []vault.ItemMetadata `json:"items"`
	}
	if err := json.Unmarshal([]byte(body), &parsed); err != nil || !parsed.Unlocked || len(parsed.Items) != 1 {
		t.Fatalf("parse list: %v %+v", err, parsed)
	}
	id := parsed.Items[0].ID

	if code, body, _ := h.do("PATCH", "/vault/items/"+id+"/policy", `{"policy":"ask_every_time"}`, true); code != 200 || !strings.Contains(body, `"policy":"ask_every_time"`) {
		t.Fatalf("patch: %d %s", code, body)
	}
	if code, _, _ := h.do("PATCH", "/vault/items/"+id+"/policy", `{"policy":"whatever"}`, true); code != 400 {
		t.Fatalf("invalid policy should be 400, got %d", code)
	}
	if code, body, _ := h.do("GET", "/vault/items?origin=https://github.com", "", true); code != 200 || !strings.Contains(body, id) {
		t.Fatalf("by origin: %d %s", code, body)
	}

	code, body, _ = h.do("GET", "/skills", "", true)
	var sk struct{ Skills []skills.Definition }
	_ = json.Unmarshal([]byte(body), &sk)
	if code != 200 || len(sk.Skills) < 3 || sk.Skills[0].Name != "qa-staging" {
		t.Fatalf("skills: %d %s", code, body)
	}
	if code, body, _ := h.do("GET", "/providers/auth", "", true); code != 200 || !strings.Contains(body, `"provider":"codex"`) {
		t.Fatalf("providers: %d %s", code, body)
	}

	if code, body, _ := h.do("DELETE", "/vault/items/"+id, "", true); code != 200 || body != `{"ok":true}` {
		t.Fatalf("delete: %d %s", code, body)
	}
	if code, body, _ := h.do("DELETE", "/vault/items/"+id, "", true); code != 404 || body != `{"ok":false}` {
		t.Fatalf("delete again: %d %s", code, body)
	}
	if code, body, _ := h.do("POST", "/vault/lock", "", true); code != 200 || body != `{"unlocked":false}` {
		t.Fatalf("lock: %d %s", code, body)
	}
	if code, body, _ := h.do("GET", "/vault/status", "", true); code != 200 || body != `{"available":true,"unlocked":false}` {
		t.Fatalf("status: %d %s", code, body)
	}
	// Locked vault operations surface as 500 {error}, like the TS server.
	if code, body, _ := h.do("PATCH", "/vault/items/"+id+"/policy", `{"policy":"never"}`, true); code != 500 || !strings.Contains(body, "Blink Vault is locked") {
		t.Fatalf("locked patch: %d %s", code, body)
	}
}

func TestCORSAndNotFound(t *testing.T) {
	h := newHarness(t, func(o *Options) { o.Vault = nil })
	code, _, hdr := h.do("OPTIONS", "/threads", "", false)
	if code != 204 || hdr.Get("Access-Control-Allow-Origin") != "*" || hdr.Get("Access-Control-Allow-Methods") != "GET, POST, PATCH, DELETE, OPTIONS" {
		t.Fatalf("preflight: %d %v", code, hdr)
	}
	if code, body, _ := h.do("GET", "/nope", "", true); code != 404 || body != `{"error":"Not found"}` {
		t.Fatalf("404: %d %s", code, body)
	}
	if code, body, _ := h.do("PUT", "/threads", "", true); code != 404 {
		t.Fatalf("wrong method must 404 (not 405): %d %s", code, body)
	}
	if code, body, _ := h.do("GET", "/vault/items", "", true); code != 501 || body != `{"error":"Vault not configured"}` {
		t.Fatalf("no vault: %d %s", code, body)
	}
	if code, body, _ := h.do("GET", "/vault/status", "", true); body != `{"available":false,"unlocked":false}` {
		t.Fatalf("status: %d %s", code, body)
	}
	if code, body, _ := h.do("POST", "/threads/x/pause", "", true); code != 404 {
		t.Fatalf("pause without handler must 404: %d %s", code, body)
	}
	if code, _, _ := h.do("POST", "/threads", "{not json", true); code != 500 {
		t.Fatalf("bad json: %d", code)
	}
	if code, body, _ := h.do("POST", "/approvals/apr_1", `{"approved":true}`, true); code != 404 || body != `{"ok":false}` {
		t.Fatalf("unknown approval: %d %s", code, body)
	}
}

func TestThreadsTurnsAndWebSocketBroadcast(t *testing.T) {
	started := make(chan StartTurnParams, 1)
	h := newHarness(t, func(o *Options) {
		o.OnStartTurn = func(_ context.Context, p StartTurnParams) error { started <- p; return nil }
		o.OnPauseThread = func(context.Context, string) error { return nil }
	})
	ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()

	// Unauthorized upgrade is rejected; ?token= works on any path (as with `ws`).
	if _, _, err := websocket.Dial(ctx, strings.Replace(h.base, "http", "ws", 1)+"/", nil); err == nil {
		t.Fatal("unauthenticated websocket should fail")
	}
	ws, _, err := websocket.Dial(ctx, strings.Replace(h.base, "http", "ws", 1)+"/any/path?token="+h.token, &websocket.DialOptions{
		HTTPHeader: http.Header{"Origin": {"http://127.0.0.1:4281"}},
	})
	if err != nil {
		t.Fatal(err)
	}
	defer ws.CloseNow()

	code, body, _ := h.do("POST", "/threads", `{"title":"T","repoPath":"/tmp/r","provider":"codex","model":"m1"}`, true)
	var created struct{ Thread types.ThreadMetadata }
	_ = json.Unmarshal([]byte(body), &created)
	if code != 201 || created.Thread.Provider != "codex" || created.Thread.Model != "m1" || created.Thread.WorktreePath != "" {
		t.Fatalf("create: %d %s", code, body)
	}
	id := created.Thread.ThreadID

	if code, body, _ := h.do("POST", "/threads/"+id+"/turns", `{"prompt":"hi","finalConfirm":false}`, true); code != 202 || body != `{"ok":true,"threadId":"`+id+`"}` {
		t.Fatalf("turn: %d %s", code, body)
	}
	select {
	case p := <-started:
		if p.Prompt != "hi" || p.FinalConfirm || p.ThreadID != id {
			t.Fatalf("turn params %+v", p)
		}
	case <-ctx.Done():
		t.Fatal("OnStartTurn not called")
	}

	// Give the server a moment to register the WS client, then broadcast.
	time.Sleep(50 * time.Millisecond)
	evt, _ := h.srv.o.Threads.AppendEvent(types.AgentEvent{ThreadID: id, Type: types.EventMessageDelta, Delta: types.Ptr("<b>&")})
	h.srv.BroadcastEvent(evt)
	_, msg, err := ws.Read(ctx)
	if err != nil {
		t.Fatal(err)
	}
	if !strings.HasPrefix(string(msg), `{"event":{`) && !strings.HasPrefix(string(msg), `{"type":"agent.event"`) {
		t.Fatalf("frame %s", msg)
	}
	if !strings.Contains(string(msg), `"delta":"<b>&"`) || !strings.Contains(string(msg), `"type":"agent.event"`) {
		t.Fatalf("frame must be unescaped agent.event: %s", msg)
	}

	if code, body, _ := h.do("GET", "/threads/"+id+"/events", "", true); code != 200 || !strings.Contains(body, evt.ID) {
		t.Fatalf("events: %d %s", code, body)
	}
	if code, body, _ := h.do("GET", "/threads", "", true); code != 200 || !strings.Contains(body, id) {
		t.Fatalf("threads: %d %s", code, body)
	}
	if code, body, _ := h.do("POST", "/threads/thr_missing/rollback", `{"checkpointId":"x"}`, true); code != 404 || body != `{"error":"Thread not found"}` {
		t.Fatalf("rollback: %d %s", code, body)
	}
	if code, _, _ := h.do("POST", "/threads/"+id+"/pause", "", true); code != 200 {
		t.Fatalf("pause: %d", code)
	}
	if code, _, _ := h.do("POST", "/threads/"+id+"/resume", "", true); code != 404 {
		t.Fatalf("resume without handler: %d", code)
	}
}

func TestApprovalRoundTrip(t *testing.T) {
	h := newHarness(t, nil)
	got := make(chan types.ApprovalDecision, 1)
	go func() {
		d, err := h.srv.RequestApproval(context.Background(), "apr_42")
		if err == nil {
			got <- d
		}
	}()
	deadline := time.Now().Add(2 * time.Second)
	for {
		code, body, _ := h.do("POST", "/approvals/apr_42", `{"approved":true,"reason":"ok"}`, true)
		if code == 200 {
			break
		}
		if time.Now().After(deadline) {
			t.Fatalf("approval never registered: %d %s", code, body)
		}
		time.Sleep(10 * time.Millisecond)
	}
	select {
	case d := <-got:
		if !d.Approved || d.Reason != "ok" || d.DecidedAt == 0 {
			t.Fatalf("decision %+v", d)
		}
	case <-time.After(2 * time.Second):
		t.Fatal("approval not delivered")
	}
}

func TestPathParam(t *testing.T) {
	cases := []struct {
		path, prefix, suffix, want string
		ok                         bool
	}{
		{"/threads/abc/events", "/threads/", "/events", "abc", true},
		{"/threads/a%2Fb/events", "/threads/", "/events", "a/b", true},
		{"/threads/events", "/threads/", "/events", "", false},
		{"/threads//events", "/threads/", "/events", "", false},
		{"/threads/a/b/events", "/threads/", "/events", "", false},
		{"/vault/items/x", "/vault/items/", "", "x", true},
		{"/vault/items/x/policy", "/vault/items/", "", "", false},
	}
	for _, c := range cases {
		got, ok := pathParam(c.path, c.prefix, c.suffix)
		if ok != c.ok || got != c.want {
			t.Errorf("pathParam(%q) = %q,%v want %q,%v", c.path, got, ok, c.want, c.ok)
		}
	}
}
