// Package agent is Ripple's native agent harness: a streaming tool-use loop
// over the llm package, with approvals, per-thread transcript persistence
// and automatic context compaction. It plugs into the daemon as the "ripple"
// provider.
package agent

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"math/rand"
	"strings"
	"sync"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/tools"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/providers"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/vault"
)

// ModelInfo describes the resolved model for a turn.
type ModelInfo struct {
	Model           string
	ContextWindow   int // tokens; 0 = 128k
	ReasoningEffort string
	Temperature     *float64
	MaxOutputTokens int
}

// Backend resolves model clients (Ripple subscription, ChatGPT plan, or an
// OpenAI-compatible endpoint) and reports sign-in state.
type Backend interface {
	Resolve(ctx context.Context, model string) (llm.Client, ModelInfo, error)
	Status(ctx context.Context) providers.AuthStatus
}

// Options configure an Agent.
type Options struct {
	Backend  Backend
	Sessions *Sessions
	// Tools builds the registry for a turn; nil = tools.Default() plus Browser.
	Tools func(cwd string) *tools.Registry
	// Browser returns the thread's browser tools (nil = no browser tools).
	Browser  func(threadID string, approve vault.ApprovalFunc) *tools.Browser
	Approval ApprovalMode
	// ApprovalSource, when set, is read per tool call (live settings).
	ApprovalSource func() ApprovalMode
	MaxSteps       int // default 200
	// Live settings sources (optional; override static defaults when set).
	MaxStepsSource           func() int
	ParallelToolsSource      func() bool
	WebFetchEnabledSource    func() bool
	CustomInstructionsSource func() string
	Sleep                    func(context.Context, time.Duration) error
}

// Agent implements providers.Adapter.
type Agent struct {
	o      Options
	mu     sync.Mutex
	always map[string]map[tools.Kind]bool // threadID → kinds approved for the session
}

// New returns the native Ripple agent.
func New(o Options) *Agent {
	if o.MaxSteps <= 0 {
		o.MaxSteps = 200
	}
	if o.Approval == "" {
		o.Approval = ApprovalAskExec
	}
	if o.Sleep == nil {
		o.Sleep = func(ctx context.Context, d time.Duration) error {
			t := time.NewTimer(d)
			defer t.Stop()
			select {
			case <-t.C:
				return nil
			case <-ctx.Done():
				return ctx.Err()
			}
		}
	}
	return &Agent{o: o, always: map[string]map[tools.Kind]bool{}}
}

func (a *Agent) ID() types.ProviderID { return types.ProviderRipple }
func (a *Agent) DisplayName() string  { return "Ripple Agent" }
func (a *Agent) CheckAuth(ctx context.Context) providers.AuthStatus {
	if a.o.Backend == nil {
		return providers.AuthStatus{Provider: types.ProviderRipple, Installed: true, Detail: "No model provider configured"}
	}
	st := a.o.Backend.Status(ctx)
	st.Provider, st.Installed = types.ProviderRipple, true
	return st
}

func (a *Agent) registry(in providers.RunInput) *tools.Registry {
	var r *tools.Registry
	if a.o.Tools != nil {
		r = a.o.Tools(in.Cwd)
	} else {
		r = tools.Default()
		if a.o.Browser != nil {
			if b := a.o.Browser(in.ThreadID, a.vaultApprover(in)); b != nil {
				for _, t := range b.Tools() {
					r.Add(t)
				}
			}
		}
	}
	if a.o.WebFetchEnabledSource != nil && !a.o.WebFetchEnabledSource() {
		r.Remove("web_fetch")
	}
	return r
}

// vaultApprover asks the user before a Vault fill whose policy is "ask",
// regardless of the approval mode (Vault policy always wins).
func (a *Agent) vaultApprover(in providers.RunInput) vault.ApprovalFunc {
	return func(ctx context.Context, item vault.ItemMetadata, origin string) (bool, error) {
		if in.AwaitApproval == nil {
			return false, nil
		}
		id := jsutil.ShortID("apr_", 12)
		in.OnEvent(types.AgentEvent{Type: types.EventApprovalRequired, ToolName: "vault.fill", ApprovalID: id,
			Action: "Fill saved " + string(item.Type) + " \"" + item.Label + "\" on " + origin,
			Reason: "Blink Vault policy requires confirmation", RiskTier: 3,
			Metadata: map[string]any{"itemId": item.ID, "origin": origin}})
		d, err := in.AwaitApproval(ctx, id)
		return err == nil && d.Approved, err
	}
}

// RunTurn runs one user turn to completion. Cancelling ctx stops cleanly.
func (a *Agent) RunTurn(ctx context.Context, in providers.RunInput) error {
	err := a.runTurn(ctx, in)
	if err != nil && ctx.Err() != nil {
		return nil // paused by the user
	}
	return err
}

func (a *Agent) runTurn(ctx context.Context, in providers.RunInput) error {
	if a.o.Backend == nil {
		return errors.New("no model provider configured: sign in to Ripple, ChatGPT, or add an OpenAI-compatible endpoint")
	}
	client, info, err := a.o.Backend.Resolve(ctx, in.Model)
	if err != nil {
		return err
	}
	if info.ContextWindow <= 0 {
		info.ContextWindow = 128_000
	}
	history, err := a.o.Sessions.Load(in.ThreadID)
	if err != nil {
		return fmt.Errorf("load session: %w", err)
	}
	user := llm.Message{Role: llm.RoleUser, Text: in.Prompt}
	history = append(history, user)
	if err := a.o.Sessions.Append(in.ThreadID, user); err != nil {
		return err
	}

	out := newStreamer(in.OnEvent)
	reg := a.registry(in)
	env := &tools.Env{
		Root: in.Cwd,
		OnTodo: func(items []tools.TodoItem) {
			if a.o.Sessions != nil {
				_ = a.o.Sessions.SaveTodos(in.ThreadID, items)
			}
			in.OnEvent(types.AgentEvent{Type: types.EventPlanUpdated, Todos: items})
		},
	}
	extra := in.SystemContext
	if a.o.CustomInstructionsSource != nil {
		if custom := strings.TrimSpace(a.o.CustomInstructionsSource()); custom != "" {
			if extra != "" {
				extra += "\n\n" + custom
			} else {
				extra = custom
			}
		}
	}
	instructions := SystemPrompt(in.Cwd, extra)
	maxSteps := a.o.MaxSteps
	if a.o.MaxStepsSource != nil {
		if ms := a.o.MaxStepsSource(); ms > 0 {
			maxSteps = ms
		}
	}
	seenCalls := map[string]int{}

	for step := 0; step < maxSteps; step++ {
		if history, err = a.maybeCompact(ctx, client, info, instructions, in.ThreadID, history, out); err != nil {
			return err
		}
		req := llm.Request{
			Model:           info.Model,
			Instructions:    instructions,
			Messages:        history,
			Tools:           reg.Specs(),
			ReasoningEffort: info.ReasoningEffort,
			Temperature:     info.Temperature,
			MaxOutputTokens: info.MaxOutputTokens,
		}
		res, err := a.stream(ctx, client, req, out)
		if err != nil {
			return err
		}
		if in.ReportUsage != nil {
			u := types.Usage{InputTokens: res.Usage.InputTokens, OutputTokens: res.Usage.OutputTokens}
			if res.Usage.CachedTokens > 0 {
				u.CachedTokens = types.Ptr(res.Usage.CachedTokens)
			}
			in.ReportUsage(u)
		}
		history = append(history, res.Message)
		if err := a.o.Sessions.Append(in.ThreadID, res.Message); err != nil {
			return err
		}
		if len(res.Message.ToolCalls) == 0 {
			return nil
		}
		for _, c := range res.Message.ToolCalls {
			sig := toolCallSig(c)
			seenCalls[sig]++
			if seenCalls[sig] >= 3 {
				msg := fmt.Sprintf("stopped: tool %q was called 3 times with identical arguments", c.Name)
				out.note(msg)
				return errors.New(msg)
			}
		}
		results := a.runTools(ctx, in, reg, env, res.Message.ToolCalls)
		history = append(history, results...)
		if err := a.o.Sessions.Append(in.ThreadID, results...); err != nil {
			return err
		}
		if ctx.Err() != nil {
			return ctx.Err()
		}
	}
	return fmt.Errorf("stopped after %d steps without finishing; send a message to continue", maxSteps)
}

const (
	maxLLMAttempts   = 4
	maxRetryDelay    = 60 * time.Second
	maxParallelTools = 4
)

func toolCallSig(c llm.ToolCall) string {
	raw := strings.TrimSpace(c.Arguments)
	if raw == "" {
		raw = "{}"
	}
	var buf bytes.Buffer
	if json.Compact(&buf, []byte(raw)) == nil {
		raw = buf.String()
	}
	return c.Name + "\x00" + raw
}

func backoffDelay(attempt int, err error) time.Duration {
	base := time.Duration(1<<(attempt-1)) * time.Second
	if base > 30*time.Second {
		base = 30 * time.Second
	}
	jitter := time.Duration(rand.Int63n(int64(base/2 + 1)))
	delay := base + jitter
	var he *llm.HTTPError
	if errors.As(err, &he) && he.RetryAfter > delay {
		delay = he.RetryAfter
	}
	if delay > maxRetryDelay {
		delay = maxRetryDelay
	}
	return delay
}

// stream calls the model with retries for transient failures.
func (a *Agent) stream(ctx context.Context, c llm.Client, req llm.Request, out *streamer) (llm.Result, error) {
	var last error
	for attempt := 0; attempt < maxLLMAttempts; attempt++ {
		if attempt > 0 {
			delay := backoffDelay(attempt, last)
			out.note(fmt.Sprintf("Model request failed (%v); retrying in %s…", last, delay.Round(100*time.Millisecond)))
			if err := a.o.Sleep(ctx, delay); err != nil {
				return llm.Result{}, err
			}
		}
		res, err := c.Stream(ctx, req, out.on)
		out.flush()
		if err == nil {
			return res, nil
		}
		if ctx.Err() != nil || !llm.Retryable(err) {
			return llm.Result{}, err
		}
		last = err
	}
	out.note(fmt.Sprintf("Model request failed after %d attempts: %v", maxLLMAttempts, last))
	return llm.Result{}, fmt.Errorf("model request failed after %d attempts: %w", maxLLMAttempts, last)
}

const (
	maxToolOutputModel = 64 << 10
	maxToolOutputEvent = 16 << 10
)

type toolRun struct {
	call   llm.ToolCall
	tool   tools.Tool
	input  map[string]any
	output string
	ok     bool
}

func (a *Agent) runTools(ctx context.Context, in providers.RunInput, reg *tools.Registry, env *tools.Env, calls []llm.ToolCall) []llm.Message {
	runs := make([]*toolRun, len(calls))
	for i, c := range calls {
		r := &toolRun{call: c}
		if err := json.Unmarshal([]byte(orEmpty(c.Arguments)), &r.input); err != nil {
			r.input = map[string]any{"raw": c.Arguments}
		}
		r.tool, _ = reg.Get(c.Name)
		in.OnEvent(types.AgentEvent{Type: types.EventToolCall, CallID: c.ID, ToolName: c.Name, Input: r.input})
		runs[i] = r
	}
	exec := func(r *toolRun) {
		if r.tool == nil {
			r.output = fmt.Sprintf("Unknown tool %q. Available: %s", r.call.Name, names(reg))
			return
		}
		if ctx.Err() != nil {
			r.output = "[aborted: turn was stopped]"
			return
		}
		if ok, why := a.approve(ctx, in, r); !ok {
			r.output = "The user denied this action" + why + ". Do not retry it; adjust your approach or ask the user."
			return
		}
		out, err := r.tool.Run(ctx, env, json.RawMessage(orEmpty(r.call.Arguments)))
		if err != nil {
			r.output = "Error: " + err.Error()
			if out != "" {
				r.output = out + "\n" + r.output
			}
			return
		}
		r.output, r.ok = out, true
	}
	parallel := true
	if a.o.ParallelToolsSource != nil {
		parallel = a.o.ParallelToolsSource()
	}
	if !parallel {
		for _, r := range runs {
			exec(r)
		}
	} else {
		for i := 0; i < len(runs); {
			if runs[i].tool == nil || runs[i].tool.Kind() != tools.KindRead {
				exec(runs[i])
				i++
				continue
			}
			j := i + 1
			for j < len(runs) && runs[j].tool != nil && runs[j].tool.Kind() == tools.KindRead {
				j++
			}
			if j-i == 1 {
				exec(runs[i])
			} else {
				sem := make(chan struct{}, maxParallelTools)
				var wg sync.WaitGroup
				for k := i; k < j; k++ {
					r := runs[k]
					wg.Add(1)
					go func() {
						defer wg.Done()
						sem <- struct{}{}
						defer func() { <-sem }()
						exec(r)
					}()
				}
				wg.Wait()
			}
			i = j
		}
	}
	msgs := make([]llm.Message, len(runs))
	for i, r := range runs {
		modelOut := tools.Truncate(r.output, maxToolOutputModel)
		in.OnEvent(types.AgentEvent{Type: types.EventToolResult, CallID: r.call.ID, ToolName: r.call.Name,
			OK: types.Ptr(r.ok), Output: types.Ptr(tools.Truncate(r.output, maxToolOutputEvent))})
		msgs[i] = llm.Message{Role: llm.RoleTool, ToolCallID: r.call.ID, Text: modelOut}
	}
	return msgs
}

func orEmpty(s string) string {
	if strings.TrimSpace(s) == "" {
		return "{}"
	}
	return s
}

func names(reg *tools.Registry) string {
	var n []string
	for _, s := range reg.Specs() {
		n = append(n, s.Name)
	}
	return strings.Join(n, ", ")
}

// approve applies the approval policy, asking the user when required.
func (a *Agent) approve(ctx context.Context, in providers.RunInput, r *toolRun) (bool, string) {
	kind := r.tool.Kind()
	mode := a.o.Approval
	if a.o.ApprovalSource != nil {
		mode = a.o.ApprovalSource()
	}
	need, deny := mode.requires(kind, r.call.Name, r.input)
	if deny {
		return false, " (read-only mode)"
	}
	if !need {
		return true, ""
	}
	a.mu.Lock()
	always := a.always[in.ThreadID][kind]
	a.mu.Unlock()
	if always {
		return true, ""
	}
	if in.AwaitApproval == nil {
		return false, " (no approver connected)"
	}
	id := jsutil.ShortID("apr_", 12)
	in.OnEvent(types.AgentEvent{Type: types.EventApprovalRequired, CallID: r.call.ID, ToolName: r.call.Name,
		Input: r.input, ApprovalID: id, Action: describe(r), Reason: reasonFor(kind), RiskTier: riskTier(kind)})
	d, err := in.AwaitApproval(ctx, id)
	if err != nil || !d.Approved {
		if d.Reason != "" {
			return false, ": " + d.Reason
		}
		return false, ""
	}
	if d.Reason == "always" {
		a.mu.Lock()
		if a.always[in.ThreadID] == nil {
			a.always[in.ThreadID] = map[tools.Kind]bool{}
		}
		a.always[in.ThreadID][kind] = true
		a.mu.Unlock()
	}
	return true, ""
}

func describe(r *toolRun) string {
	for _, k := range []string{"command", "url", "path", "action", "expression"} {
		if v, ok := r.input[k].(string); ok && v != "" {
			return r.call.Name + ": " + tools.Truncate(v, 400)
		}
	}
	return r.call.Name
}

func reasonFor(k tools.Kind) string {
	switch k {
	case tools.KindExec:
		return "Run a shell command"
	case tools.KindWrite:
		return "Modify files in the workspace"
	case tools.KindBrowser:
		return "Act on a web page"
	}
	return ""
}

func riskTier(k tools.Kind) int {
	switch k {
	case tools.KindExec:
		return 2
	case tools.KindWrite, tools.KindBrowser:
		return 1
	}
	return 0
}

// streamer coalesces token deltas into readable event-sized chunks so the
// JSONL log holds tens of events per answer, not thousands.
type streamer struct {
	emit func(types.AgentEvent)
	kind llm.EventKind
	buf  strings.Builder
}

func newStreamer(emit func(types.AgentEvent)) *streamer { return &streamer{emit: emit} }

func (s *streamer) on(e llm.Event) {
	if e.Kind != s.kind {
		s.flush()
		s.kind = e.Kind
	}
	s.buf.WriteString(e.Delta)
	if s.buf.Len() >= 120 || (s.buf.Len() >= 24 && strings.ContainsAny(e.Delta, "\n.!?")) {
		s.flush()
	}
}

func (s *streamer) flush() {
	if s.buf.Len() == 0 {
		return
	}
	t := types.EventMessageDelta
	if s.kind == llm.EventReasoning {
		t = types.EventThinking
	}
	s.emit(types.AgentEvent{Type: t, Delta: types.Ptr(s.buf.String())})
	s.buf.Reset()
}

func (s *streamer) note(text string) {
	s.flush()
	s.emit(types.AgentEvent{Type: types.EventThinking, Delta: types.Ptr(text + "\n")})
}
