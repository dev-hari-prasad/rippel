// Package providers contains the BYOS (bring-your-own-subscription) adapters
// for Claude Code, OpenCode, Codex and Antigravity. Each adapter shells out to
// the user's installed CLI and normalizes its stdout/JSON-lines stream into
// canonical AgentEvents.
package providers

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"strings"
	"sync"
	"syscall"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
)

// AuthStatus is one entry of GET /providers/auth.
type AuthStatus struct {
	Provider      types.ProviderID `json:"provider"`
	Installed     bool             `json:"installed"`
	Authenticated bool             `json:"authenticated"`
	Detail        string           `json:"detail"`
}

// RunInput is the input of one agent turn.
type RunInput struct {
	ThreadID      string
	ParentID      *string
	Prompt        string
	Cwd           string
	Model         string
	SystemContext string
	// OnEvent receives normalized events. Calls are serialized.
	OnEvent func(types.AgentEvent)
	// AwaitApproval blocks until the user resolves approvalID (after the
	// adapter emitted tool.approval_required). Nil means auto-deny.
	AwaitApproval func(ctx context.Context, approvalID string) (types.ApprovalDecision, error)
	// ReportUsage accumulates token usage for turn.completed. Optional.
	ReportUsage func(types.Usage)
}

// Adapter is a BYOS provider.
type Adapter interface {
	ID() types.ProviderID
	DisplayName() string
	CheckAuth(ctx context.Context) AuthStatus
	// RunTurn blocks until the provider exits. Cancelling ctx sends SIGTERM;
	// a signal-terminated provider is treated as a clean stop.
	RunTurn(ctx context.Context, in RunInput) error
}

// CLIAdapter is a CLI-backed adapter.
type CLIAdapter struct {
	id          types.ProviderID
	displayName string
	binary      string
	buildArgs   func(in RunInput) []string
}

func (a *CLIAdapter) ID() types.ProviderID { return a.id }
func (a *CLIAdapter) DisplayName() string  { return a.displayName }
func (a *CLIAdapter) Binary() string       { return a.binary }
func (a *CLIAdapter) Args(in RunInput) []string {
	return a.buildArgs(in)
}

func (a *CLIAdapter) CheckAuth(context.Context) AuthStatus {
	_, err := exec.LookPath(a.binary)
	installed := err == nil
	detail := a.binary + " not installed"
	if installed {
		detail = a.binary + " found in PATH"
	}
	return AuthStatus{Provider: a.id, Installed: installed, Authenticated: installed, Detail: detail}
}

func (a *CLIAdapter) RunTurn(ctx context.Context, in RunInput) error {
	cmd := exec.CommandContext(ctx, a.binary, a.buildArgs(in)...)
	cmd.Dir = in.Cwd
	cmd.Env = os.Environ()
	cmd.Cancel = func() error { return cmd.Process.Signal(syscall.SIGTERM) }
	// Grandchildren may inherit stdout/stderr; bound how long we wait for
	// those pipes to close after the provider itself exits.
	cmd.WaitDelay = 3 * time.Second
	cmd.Stdin = nil // equivalent to an immediately-closed stdin pipe

	var emitMu sync.Mutex
	emit := func(e types.AgentEvent) {
		if in.OnEvent == nil {
			return
		}
		emitMu.Lock()
		defer emitMu.Unlock()
		in.OnEvent(e)
	}
	stdout := &lineWriter{onLine: func(line string) {
		if evt, ok := ParseLine(line, in.ThreadID, in.ParentID); ok {
			emit(evt)
		}
	}}
	cmd.Stdout = stdout
	cmd.Stderr = writerFunc(func(b []byte) {
		emit(types.AgentEvent{
			ThreadID: in.ThreadID, ParentID: in.ParentID,
			Type: types.EventThinking, Delta: types.Ptr(string(b)),
		})
	})

	if err := cmd.Start(); err != nil {
		return fmt.Errorf("start %s: %w", a.binary, err)
	}
	err := cmd.Wait()
	stdout.flush()
	if err == nil || errors.Is(err, exec.ErrWaitDelay) {
		return nil
	}
	var exitErr *exec.ExitError
	if errors.As(err, &exitErr) {
		// code === null in Node: terminated by a signal → clean stop.
		if exitErr.ExitCode() == -1 {
			return nil
		}
		return fmt.Errorf("%s exited with code %d", a.displayName, exitErr.ExitCode())
	}
	if ctx.Err() != nil {
		return nil
	}
	return err
}

// lineWriter splits a byte stream into lines (without the trailing newline).
type lineWriter struct {
	mu     sync.Mutex
	buf    []byte
	onLine func(string)
}

func (w *lineWriter) Write(p []byte) (int, error) {
	w.mu.Lock()
	defer w.mu.Unlock()
	w.buf = append(w.buf, p...)
	for {
		i := bytes.IndexByte(w.buf, '\n')
		if i < 0 {
			break
		}
		line := string(w.buf[:i])
		w.buf = w.buf[i+1:]
		w.onLine(line)
	}
	return len(p), nil
}

// flush emits a trailing partial line, if any.
func (w *lineWriter) flush() {
	w.mu.Lock()
	defer w.mu.Unlock()
	if len(w.buf) > 0 && strings.TrimSpace(string(w.buf)) != "" {
		w.onLine(string(w.buf))
	}
	w.buf = nil
}

type writerFunc func([]byte)

func (f writerFunc) Write(p []byte) (int, error) {
	f(append([]byte(nil), p...))
	return len(p), nil
}

// ParseLine normalizes one provider stdout line. JSON objects with a string
// delta/text/content become thinking or message.delta events; everything
// else is forwarded verbatim (plus newline) as message.delta. Blank lines are
// dropped (ok=false).
func ParseLine(line, threadID string, parentID *string) (types.AgentEvent, bool) {
	trimmed := strings.TrimSpace(line)
	if trimmed == "" {
		return types.AgentEvent{}, false
	}
	base := types.AgentEvent{ThreadID: threadID, ParentID: parentID}
	if strings.HasPrefix(trimmed, "{") {
		var parsed map[string]any
		if err := json.Unmarshal([]byte(trimmed), &parsed); err == nil {
			delta := ""
			for _, k := range []string{"delta", "text", "content"} {
				if s, ok := parsed[k].(string); ok {
					delta = s
					break
				}
			}
			if parsed["type"] == "thinking" && delta != "" {
				base.Type, base.Delta = types.EventThinking, types.Ptr(delta)
				return base, true
			}
			if delta != "" {
				base.Type, base.Delta = types.EventMessageDelta, types.Ptr(delta)
				return base, true
			}
		}
	}
	base.Type, base.Delta = types.EventMessageDelta, types.Ptr(line+"\n")
	return base, true
}

// NewOpenCode returns the OpenCode adapter (`opencode`).
func NewOpenCode() *CLIAdapter {
	return &CLIAdapter{id: types.ProviderOpenCode, displayName: "OpenCode", binary: "opencode",
		buildArgs: func(in RunInput) []string {
			args := []string{"run", in.Prompt}
			if in.Model != "" {
				args = append(args, "--model", in.Model)
			}
			return args
		}}
}

// NewCodex returns the Codex adapter (`codex`).
func NewCodex() *CLIAdapter {
	return &CLIAdapter{id: types.ProviderCodex, displayName: "Codex", binary: "codex",
		buildArgs: func(in RunInput) []string {
			args := []string{"exec", in.Prompt}
			if in.Model != "" {
				args = append(args, "--model", in.Model)
			}
			return args
		}}
}

// NewAntigravity returns the Antigravity adapter (`agy`).
func NewAntigravity() *CLIAdapter {
	return &CLIAdapter{id: types.ProviderAntigravity, displayName: "Antigravity", binary: "agy",
		buildArgs: func(in RunInput) []string {
			args := []string{"--prompt", in.Prompt}
			if in.Model != "" {
				args = append(args, "--model", in.Model)
			}
			return args
		}}
}

// Registry maps provider ids to adapters, preserving registration order.
type Registry struct {
	order    []types.ProviderID
	adapters map[types.ProviderID]Adapter
}

// NewRegistry registers custom adapters, or the four defaults when none given.
func NewRegistry(custom ...Adapter) *Registry {
	if len(custom) == 0 {
		custom = []Adapter{NewCodex(), NewOpenCode(), NewAntigravity()}
	}
	r := &Registry{adapters: map[types.ProviderID]Adapter{}}
	for _, a := range custom {
		if _, ok := r.adapters[a.ID()]; !ok {
			r.order = append(r.order, a.ID())
		}
		r.adapters[a.ID()] = a
	}
	return r
}

// Get returns the adapter or an "Unknown provider" error.
func (r *Registry) Get(id types.ProviderID) (Adapter, error) {
	a, ok := r.adapters[id]
	if !ok {
		return nil, fmt.Errorf("Unknown provider: %s", id)
	}
	return a, nil
}

// List returns adapters in registration order.
func (r *Registry) List() []Adapter {
	out := make([]Adapter, 0, len(r.order))
	for _, id := range r.order {
		out = append(out, r.adapters[id])
	}
	return out
}

// CheckAllAuth checks every adapter concurrently, preserving order.
func (r *Registry) CheckAllAuth(ctx context.Context) []AuthStatus {
	list := r.List()
	out := make([]AuthStatus, len(list))
	var wg sync.WaitGroup
	for i, a := range list {
		wg.Add(1)
		go func() {
			defer wg.Done()
			out[i] = a.CheckAuth(ctx)
		}()
	}
	wg.Wait()
	return out
}
