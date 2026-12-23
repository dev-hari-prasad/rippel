// Package rpc is the token-authenticated HTTP + WebSocket RPC server bound to
// 127.0.0.1 for agent-ui and the `ripple` CLI. Routes, status codes and JSON
// shapes match the original TypeScript RpcServer exactly.
package rpc

import (
	"bytes"
	"context"
	"crypto/subtle"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"log/slog"
	"net"
	"net/http"
	"net/url"
	"os"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/coder/websocket"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/providers"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/skills"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/threads"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/vault"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/worktree"
)

// StartTurnParams is the body of POST /threads/:id/turns.
type StartTurnParams struct {
	ThreadID     string
	Prompt       string
	Provider     types.ProviderID // "" = thread default
	Model        string
	FinalConfirm bool
}

// Options configures the server. Optional dependencies may be nil.
type Options struct {
	Port      int    // 0 = ephemeral
	Host      string // default 127.0.0.1
	Token     string // default random 24-byte base64url
	Threads   *threads.Store
	Worktrees *worktree.Manager
	Vault     *vault.Store
	Providers *providers.Registry
	Skills    *skills.Runner
	Logger    *slog.Logger

	// OnStartTurn runs in the background after the 202 response; ctx is
	// cancelled when the server shuts down.
	OnStartTurn func(ctx context.Context, p StartTurnParams) error
	// Agent serves authenticated /agent/* routes (native agent settings).
	Agent          http.Handler
	OnPauseThread  func(ctx context.Context, threadID string) error
	OnResumeThread func(ctx context.Context, threadID string) error
}

// Info is returned by Start.
type Info struct {
	Host  string `json:"host"`
	Port  int    `json:"port"`
	Token string `json:"token"`
}

type wsClient struct {
	conn *websocket.Conn
	send chan []byte
}

// Server is the RPC server.
type Server struct {
	o      Options
	token  string
	log    *slog.Logger
	srv    *http.Server
	ln     net.Listener
	port   int
	ctx    context.Context
	cancel context.CancelFunc
	bg     sync.WaitGroup

	mu        sync.Mutex
	clients   map[*wsClient]struct{}
	approvals map[string]chan types.ApprovalDecision
}

// New builds a server; call Start to listen.
func New(o Options) *Server {
	if o.Host == "" {
		o.Host = "127.0.0.1"
	}
	if o.Token == "" {
		o.Token = jsutil.RandomToken(24)
	}
	if o.Logger == nil {
		o.Logger = slog.New(slog.NewTextHandler(os.Stderr, nil))
	}
	ctx, cancel := context.WithCancel(context.Background())
	return &Server{
		o: o, token: o.Token, log: o.Logger, ctx: ctx, cancel: cancel,
		clients: map[*wsClient]struct{}{}, approvals: map[string]chan types.ApprovalDecision{},
	}
}

// Token returns the bearer token.
func (s *Server) Token() string { return s.token }

// Port returns the bound port (after Start).
func (s *Server) Port() int { return s.port }

// Context is cancelled on Stop; background turns derive from it.
func (s *Server) Context() context.Context { return s.ctx }

// Go runs fn in the background, tracked for graceful shutdown.
func (s *Server) Go(fn func()) {
	s.bg.Add(1)
	go func() { defer s.bg.Done(); fn() }()
}

func (s *Server) verifyBearer(h string) bool {
	if !strings.HasPrefix(h, "Bearer ") {
		return false
	}
	cand := strings.TrimSpace(h[len("Bearer "):])
	return subtle.ConstantTimeCompare([]byte(cand), []byte(s.token)) == 1
}

// Start initializes the thread store and begins listening.
func (s *Server) Start() (Info, error) {
	if err := s.o.Threads.Init(); err != nil {
		return Info{}, err
	}
	ln, err := net.Listen("tcp", net.JoinHostPort(s.o.Host, strconv.Itoa(s.o.Port)))
	if err != nil {
		return Info{}, fmt.Errorf("listen: %w", err)
	}
	s.ln = ln
	s.port = ln.Addr().(*net.TCPAddr).Port
	s.srv = &http.Server{
		Handler:           s,
		ReadHeaderTimeout: 10 * time.Second,
		BaseContext:       func(net.Listener) context.Context { return s.ctx },
	}
	go func() {
		if err := s.srv.Serve(ln); err != nil && !errors.Is(err, http.ErrServerClosed) {
			s.log.Error("rpc server stopped", "err", err)
		}
	}()
	return Info{Host: s.o.Host, Port: s.port, Token: s.token}, nil
}

// Stop closes WebSocket clients, cancels background turns, and drains HTTP.
func (s *Server) Stop(ctx context.Context) error {
	s.cancel()
	s.mu.Lock()
	for c := range s.clients {
		_ = c.conn.Close(websocket.StatusGoingAway, "server shutting down")
		delete(s.clients, c)
	}
	s.mu.Unlock()
	var err error
	if s.srv != nil {
		err = s.srv.Shutdown(ctx)
	}
	done := make(chan struct{})
	go func() { s.bg.Wait(); close(done) }()
	select {
	case <-done:
	case <-ctx.Done():
		if err == nil {
			err = ctx.Err()
		}
	}
	return err
}

// BroadcastEvent sends {type:"agent.event", event} to every WS client.
func (s *Server) BroadcastEvent(evt types.AgentEvent) {
	payload, err := jsutil.Marshal(map[string]any{"type": "agent.event", "event": evt})
	if err != nil {
		return
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	for c := range s.clients {
		select {
		case c.send <- payload:
		default: // slow consumer: drop it rather than block turns
			_ = c.conn.Close(websocket.StatusPolicyViolation, "client too slow")
			delete(s.clients, c)
		}
	}
}

// RequestApproval blocks until POST /approvals/:id resolves it or ctx ends.
func (s *Server) RequestApproval(ctx context.Context, approvalID string) (types.ApprovalDecision, error) {
	ch := make(chan types.ApprovalDecision, 1)
	s.mu.Lock()
	s.approvals[approvalID] = ch
	s.mu.Unlock()
	select {
	case d := <-ch:
		return d, nil
	case <-ctx.Done():
		s.mu.Lock()
		delete(s.approvals, approvalID)
		s.mu.Unlock()
		return types.ApprovalDecision{}, ctx.Err()
	}
}

// ResolveApproval delivers a decision; false if nobody is waiting.
func (s *Server) ResolveApproval(d types.ApprovalDecision) bool {
	s.mu.Lock()
	ch, ok := s.approvals[d.ApprovalID]
	delete(s.approvals, d.ApprovalID)
	s.mu.Unlock()
	if ok {
		ch <- d
	}
	return ok
}

func isUpgrade(r *http.Request) bool {
	return strings.EqualFold(r.Header.Get("Upgrade"), "websocket") &&
		strings.Contains(strings.ToLower(r.Header.Get("Connection")), "upgrade")
}

// ServeHTTP implements http.Handler.
func (s *Server) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	if isUpgrade(r) {
		s.serveWS(w, r)
		return
	}
	h := w.Header()
	h.Set("Access-Control-Allow-Origin", "*")
	h.Set("Access-Control-Allow-Headers", "Authorization, Content-Type")
	h.Set("Access-Control-Allow-Methods", "GET, POST, PATCH, DELETE, OPTIONS")
	if r.Method == http.MethodOptions {
		w.WriteHeader(http.StatusNoContent)
		return
	}
	if !s.verifyBearer(r.Header.Get("Authorization")) {
		writeJSON(w, http.StatusUnauthorized, map[string]any{"error": "Unauthorized"})
		return
	}
	if s.o.Agent != nil && strings.HasPrefix(r.URL.Path, "/agent/") {
		s.o.Agent.ServeHTTP(w, r)
		return
	}
	if err := s.route(w, r); err != nil {
		var he *httpError
		if errors.As(err, &he) {
			writeJSON(w, he.status, map[string]any{"error": he.msg})
			return
		}
		writeJSON(w, http.StatusInternalServerError, map[string]any{"error": err.Error()})
	}
}

func (s *Server) serveWS(w http.ResponseWriter, r *http.Request) {
	ok := s.verifyBearer(r.Header.Get("Authorization"))
	if !ok {
		if t, has := r.URL.Query()["token"]; has && len(t) > 0 {
			ok = s.verifyBearer("Bearer " + t[0])
		}
	}
	if !ok {
		w.WriteHeader(http.StatusUnauthorized)
		return
	}
	conn, err := websocket.Accept(w, r, &websocket.AcceptOptions{
		// Auth is the bearer token; agent-ui reaches us through the Vite proxy
		// (Origin 127.0.0.1:4281 ≠ Host), matching the TS `ws` server which
		// performed no Origin check.
		InsecureSkipVerify: true,
	})
	if err != nil {
		return
	}
	c := &wsClient{conn: conn, send: make(chan []byte, 256)}
	s.mu.Lock()
	s.clients[c] = struct{}{}
	s.mu.Unlock()

	ctx := conn.CloseRead(s.ctx) // we only push; this handles pings/close frames
	defer func() {
		s.mu.Lock()
		delete(s.clients, c)
		s.mu.Unlock()
		_ = conn.CloseNow()
	}()
	for {
		select {
		case <-ctx.Done():
			return
		case msg := <-c.send:
			wctx, cancel := context.WithTimeout(ctx, 10*time.Second)
			err := conn.Write(wctx, websocket.MessageText, msg)
			cancel()
			if err != nil {
				return
			}
		}
	}
}

type httpError struct {
	status int
	msg    string
}

func (e *httpError) Error() string { return e.msg }

func writeJSON(w http.ResponseWriter, status int, v any) {
	body, err := jsutil.Marshal(v)
	if err != nil {
		status, body = http.StatusInternalServerError, []byte(`{"error":"encode failure"}`)
	}
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	_, _ = w.Write(body)
}

// readJSON mirrors the TS readJson: empty body → {}, invalid JSON → error.
func readJSON(r *http.Request, out any) error {
	raw, err := io.ReadAll(io.LimitReader(r.Body, 32<<20))
	if err != nil {
		return err
	}
	raw = bytes.TrimSpace(raw)
	if len(raw) == 0 {
		return nil
	}
	return json.Unmarshal(raw, out)
}

// pathParam matches /prefix/<seg>/suffix (suffix may be "") against the
// escaped path and returns the decoded segment.
func pathParam(escaped, prefix, suffix string) (string, bool) {
	if len(escaped) < len(prefix)+len(suffix) ||
		!strings.HasPrefix(escaped, prefix) || !strings.HasSuffix(escaped, suffix) {
		return "", false
	}
	seg := escaped[len(prefix) : len(escaped)-len(suffix)]
	if seg == "" || strings.Contains(seg, "/") {
		return "", false
	}
	dec, err := url.PathUnescape(seg)
	if err != nil {
		return "", false
	}
	return dec, true
}

// jsString mirrors String(x ?? def) for loosely-typed JSON bodies.
func jsString(v any, def string) string {
	switch x := v.(type) {
	case nil:
		return def
	case string:
		return x
	case bool:
		return strconv.FormatBool(x)
	case float64:
		return strconv.FormatFloat(x, 'f', -1, 64)
	default:
		return jsutil.Stringify(x)
	}
}

// optString mirrors `body.x ? String(body.x) : undefined`.
func optString(v any) string {
	if !jsutil.Truthy(v) {
		return ""
	}
	return jsString(v, "")
}

func (s *Server) requireVault() (*vault.Store, error) {
	if s.o.Vault == nil {
		return nil, &httpError{http.StatusNotImplemented, "Vault not configured"}
	}
	return s.o.Vault, nil
}

func (s *Server) route(w http.ResponseWriter, r *http.Request) error {
	ctx := r.Context()
	m := r.Method
	p := r.URL.Path
	ep := r.URL.EscapedPath()

	switch {
	case m == http.MethodGet && p == "/health":
		writeJSON(w, 200, map[string]any{"ok": true, "port": s.port})
		return nil

	case m == http.MethodGet && p == "/providers/auth":
		statuses := []providers.AuthStatus{}
		if s.o.Providers != nil {
			statuses = s.o.Providers.CheckAllAuth(ctx)
		}
		writeJSON(w, 200, map[string]any{"providers": statuses})
		return nil

	case m == http.MethodGet && p == "/skills":
		list := []skills.Definition{}
		if s.o.Skills != nil {
			list = s.o.Skills.List(r.URL.Query().Get("repoPath"))
		}
		writeJSON(w, 200, map[string]any{"skills": list})
		return nil

	case m == http.MethodGet && p == "/vault/status":
		writeJSON(w, 200, map[string]any{
			"available": s.o.Vault != nil,
			"unlocked":  s.o.Vault != nil && s.o.Vault.IsUnlocked(),
		})
		return nil

	case m == http.MethodPost && p == "/vault/unlock":
		v, err := s.requireVault()
		if err != nil {
			return err
		}
		ok, err := v.Unlock(ctx, "Unlock Ripple Browser Vault")
		if err != nil {
			return err
		}
		status := 200
		if !ok {
			status = 403
		}
		writeJSON(w, status, map[string]any{"unlocked": ok})
		return nil

	case m == http.MethodPost && p == "/vault/lock":
		if s.o.Vault != nil {
			s.o.Vault.Lock()
		}
		writeJSON(w, 200, map[string]any{"unlocked": false})
		return nil

	case m == http.MethodGet && p == "/vault/items":
		v, err := s.requireVault()
		if err != nil {
			return err
		}
		var items []vault.ItemMetadata
		if origin := r.URL.Query().Get("origin"); origin != "" {
			items, err = v.ListForOrigin(ctx, origin)
		} else {
			items, err = v.ListAllMetadata(ctx)
		}
		if err != nil {
			return err
		}
		writeJSON(w, 200, map[string]any{"unlocked": v.IsUnlocked(), "items": items})
		return nil

	case m == http.MethodPost && p == "/vault/items":
		v, err := s.requireVault()
		if err != nil {
			return err
		}
		var body struct {
			Type          vault.ItemType `json:"type"`
			Label         any            `json:"label"`
			AllowedOrigin any            `json:"allowedOrigin"`
			Policy        vault.Policy   `json:"policy"`
			UsernameHint  any            `json:"usernameHint"`
			Secret        vault.Secret   `json:"secret"`
		}
		if err := readJSON(r, &body); err != nil {
			return err
		}
		if body.Type == "" {
			body.Type = vault.TypeLogin
		}
		if !body.Type.Valid() {
			return &httpError{400, fmt.Sprintf("invalid vault item type %q", body.Type)}
		}
		if body.Policy != "" && !body.Policy.Valid() {
			return &httpError{400, fmt.Sprintf("invalid policy %q", body.Policy)}
		}
		item, err := v.AddItem(ctx, vault.AddParams{
			Type:          body.Type,
			Label:         jsString(body.Label, "Untitled"),
			AllowedOrigin: jsString(body.AllowedOrigin, "https://localhost"),
			Policy:        body.Policy,
			UsernameHint:  optString(body.UsernameHint),
			Secret:        body.Secret,
		})
		body.Secret = vault.Secret{}
		if err != nil {
			return err
		}
		writeJSON(w, 201, map[string]any{"item": item})
		return nil
	}

	if id, ok := pathParam(ep, "/vault/items/", "/policy"); ok && m == http.MethodPatch {
		v, err := s.requireVault()
		if err != nil {
			return err
		}
		var body struct {
			Policy vault.Policy `json:"policy"`
		}
		if err := readJSON(r, &body); err != nil {
			return err
		}
		if !body.Policy.Valid() {
			return &httpError{400, fmt.Sprintf("invalid policy %q", body.Policy)}
		}
		item, err := v.UpdatePolicy(ctx, id, body.Policy)
		if err != nil {
			return err
		}
		writeJSON(w, 200, map[string]any{"item": item})
		return nil
	}

	if id, ok := pathParam(ep, "/vault/items/", ""); ok && m == http.MethodDelete {
		v, err := s.requireVault()
		if err != nil {
			return err
		}
		deleted, err := v.DeleteItem(ctx, id)
		if err != nil {
			return err
		}
		status := 200
		if !deleted {
			status = 404
		}
		writeJSON(w, status, map[string]any{"ok": deleted})
		return nil
	}

	if m == http.MethodGet && p == "/threads" {
		list, err := s.o.Threads.ListThreads()
		if err != nil {
			return err
		}
		writeJSON(w, 200, map[string]any{"threads": list})
		return nil
	}

	if m == http.MethodPost && p == "/threads" {
		var body map[string]any
		if err := readJSON(r, &body); err != nil {
			return err
		}
		wd, err := os.Getwd()
		if err != nil {
			return err
		}
		repo := jsString(body["repoPath"], wd)
		provider := types.ProviderRipple
		if pv, ok := body["provider"].(string); ok && pv != "" {
			provider = types.ProviderID(pv)
		}
		thread, err := s.o.Threads.CreateThread(threads.CreateParams{
			Title:    jsString(body["title"], "New Thread"),
			RepoPath: repo,
			Provider: provider,
			Model:    optString(body["model"]),
		})
		if err != nil {
			return err
		}
		if jsutil.Truthy(body["useWorktree"]) {
			wt, err := s.o.Worktrees.CreateWorktree(ctx, repo, thread.ThreadID)
			if err != nil {
				return err
			}
			thread, err = s.o.Threads.UpdateThread(thread.ThreadID, threads.Patch{
				WorktreePath: &wt.WorktreePath, DevPort: &wt.DevPort,
			})
			if err != nil {
				return err
			}
		}
		writeJSON(w, 201, map[string]any{"thread": thread})
		return nil
	}

	if id, ok := pathParam(ep, "/threads/", "/events"); ok && m == http.MethodGet {
		events, err := s.o.Threads.GetEvents(id)
		if err != nil {
			return err
		}
		writeJSON(w, 200, map[string]any{"events": events})
		return nil
	}

	if id, ok := pathParam(ep, "/threads/", "/turns"); ok && m == http.MethodPost {
		var body map[string]any
		if err := readJSON(r, &body); err != nil {
			return err
		}
		params := StartTurnParams{
			ThreadID:     id,
			Prompt:       jsString(body["prompt"], ""),
			Model:        optString(body["model"]),
			FinalConfirm: true,
		}
		if pv, ok := body["provider"].(string); ok {
			params.Provider = types.ProviderID(pv)
		}
		if fc, present := body["finalConfirm"]; present && fc != nil {
			params.FinalConfirm = jsutil.Truthy(fc)
		}
		if s.o.OnStartTurn != nil {
			s.Go(func() {
				if err := s.o.OnStartTurn(s.ctx, params); err != nil {
					s.log.Warn("turn failed", "threadId", id, "err", err)
				}
			})
		}
		writeJSON(w, 202, map[string]any{"ok": true, "threadId": id})
		return nil
	}

	if id, ok := pathParam(ep, "/threads/", "/rollback"); ok && m == http.MethodPost {
		var body map[string]any
		if err := readJSON(r, &body); err != nil {
			return err
		}
		thread, found, err := s.o.Threads.GetThread(id)
		if err != nil {
			return err
		}
		if !found {
			writeJSON(w, 404, map[string]any{"error": "Thread not found"})
			return nil
		}
		dir := thread.WorktreePath
		if dir == "" {
			dir = thread.RepoPath
		}
		cp, err := s.o.Worktrees.RollbackToCheckpoint(ctx, dir, id, jsString(body["checkpointId"], ""))
		if err != nil {
			return err
		}
		writeJSON(w, 200, map[string]any{"ok": true, "checkpoint": cp})
		return nil
	}

	if id, ok := pathParam(ep, "/approvals/", ""); ok && m == http.MethodPost {
		var body map[string]any
		if err := readJSON(r, &body); err != nil {
			return err
		}
		resolved := s.ResolveApproval(types.ApprovalDecision{
			ApprovalID: id,
			Approved:   jsutil.Truthy(body["approved"]),
			DecidedAt:  jsutil.NowMillis(),
			Reason:     optString(body["reason"]),
		})
		status := 200
		if !resolved {
			status = 404
		}
		writeJSON(w, status, map[string]any{"ok": resolved})
		return nil
	}

	if id, ok := pathParam(ep, "/threads/", "/pause"); ok && m == http.MethodPost && s.o.OnPauseThread != nil {
		if err := s.o.OnPauseThread(ctx, id); err != nil {
			return err
		}
		writeJSON(w, 200, map[string]any{"ok": true})
		return nil
	}

	if id, ok := pathParam(ep, "/threads/", "/resume"); ok && m == http.MethodPost && s.o.OnResumeThread != nil {
		if err := s.o.OnResumeThread(ctx, id); err != nil {
			return err
		}
		writeJSON(w, 200, map[string]any{"ok": true})
		return nil
	}

	writeJSON(w, 404, map[string]any{"error": "Not found"})
	return nil
}
