// Package orchestrator wires the stores, providers, vault and RPC server into
// the sidecar daemon (the Go port of `startOrchestrator` in index.ts).
package orchestrator

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"log/slog"
	"os"
	"path/filepath"
	"strconv"
	"sync"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/config"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/memory"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/providers"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/rpc"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/skills"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/threads"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/vault"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/worktree"
)

// DefaultPort is the sidecar's well-known RPC port.
const DefaultPort = 4280

// Options configure the daemon. Zero values fall back to the env contract:
// RIPPLE_HOME, RIPPLE_ORCHESTRATOR_PORT, RIPPLE_DEV_TOKEN, RIPPLE_LOGIN_DATA_PATH.
type Options struct {
	Port      *int // nil = env or 4280; 0 = ephemeral
	Host      string
	BaseDir   string
	Token     string
	Providers *providers.Registry
	Logger    *slog.Logger
	// AgentSecrets stores model API keys/tokens; nil = macOS Keychain.
	AgentSecrets config.Secrets
}

// Daemon is a running orchestrator.
type Daemon struct {
	connFile  string
	RPC       *rpc.Server
	Threads   *threads.Store
	Worktrees *worktree.Manager
	Vault     *vault.Store
	Providers *providers.Registry
	Agent     *agent.Agent
	AgentCfg  *config.Backend
	Info      rpc.Info

	memory *memory.Store
	skills *skills.Runner

	mu     sync.Mutex
	active map[string]context.CancelFunc
}

// PortFromEnv resolves RIPPLE_ORCHESTRATOR_PORT (default 4280).
func PortFromEnv() (int, error) {
	v, ok := os.LookupEnv("RIPPLE_ORCHESTRATOR_PORT")
	if !ok || v == "" {
		return DefaultPort, nil
	}
	p, err := strconv.Atoi(v)
	if err != nil || p < 0 || p > 65535 {
		return 0, fmt.Errorf("invalid RIPPLE_ORCHESTRATOR_PORT %q", v)
	}
	return p, nil
}

// Start builds every component and starts listening.
func Start(o Options) (*Daemon, error) {
	baseDir := o.BaseDir
	if baseDir == "" {
		baseDir = os.Getenv("RIPPLE_HOME")
	}
	sub := func(name string) string {
		if baseDir == "" {
			return ""
		}
		return filepath.Join(baseDir, name)
	}

	var backend vault.Backend = vault.NewMemoryBackend()
	if p := os.Getenv("RIPPLE_LOGIN_DATA_PATH"); p != "" {
		backend = vault.NewLoginDataBackend(p, nil)
	}
	home := baseDir
	if home == "" {
		h, err := os.UserHomeDir()
		if err != nil {
			return nil, err
		}
		home = filepath.Join(h, ".ripple")
	}
	vaultStore := vault.NewStore(vault.StoreOptions{PolicyPath: sub("blink-policies.json"), Backend: backend})
	secrets := o.AgentSecrets
	if secrets == nil {
		secrets = config.Keychain{}
	}
	agentCfg := config.NewBackend(config.NewStore(filepath.Join(home, "agent.json")), secrets)
	pool := &agent.BrowserPool{Vault: vaultStore, ArtifactDir: sub("artifacts"), DownloadDir: sub("downloads")}
	native := agent.New(agent.Options{
		Backend:  agentCfg,
		Sessions: agent.NewSessions(filepath.Join(home, "sessions")),
		Browser:  pool.For,
		ApprovalSource: func() agent.ApprovalMode {
			f, err := agentCfg.Store.Load()
			if err != nil {
				return agent.ApprovalAskExec
			}
			return agent.ParseApprovalMode(f.Approval)
		},
		MaxStepsSource: func() int {
			f, err := agentCfg.Store.Load()
			if err != nil {
				return 0
			}
			return f.MaxSteps
		},
		ParallelToolsSource: func() bool {
			f, err := agentCfg.Store.Load()
			if err != nil {
				return true
			}
			return f.EffectiveParallelTools()
		},
		WebFetchEnabledSource: func() bool {
			f, err := agentCfg.Store.Load()
			if err != nil {
				return true
			}
			return f.EffectiveWebFetchEnabled()
		},
		CustomInstructionsSource: func() string {
			f, err := agentCfg.Store.Load()
			if err != nil {
				return ""
			}
			return f.CustomInstructions
		},
	})
	if o.Providers == nil {
		// The native Ripple agent is the default; external coding-agent CLIs
		// stay available as bring-your-own options. Claude Code is not offered.
		o.Providers = providers.NewRegistry(native, providers.NewCodex(), providers.NewOpenCode(), providers.NewAntigravity())
	}
	port := 0
	if o.Port != nil {
		port = *o.Port
	} else {
		p, err := PortFromEnv()
		if err != nil {
			return nil, err
		}
		port = p
	}
	token := o.Token
	if token == "" {
		token = os.Getenv("RIPPLE_DEV_TOKEN")
	}
	host := o.Host
	if host == "" {
		host = "127.0.0.1"
	}

	d := &Daemon{
		Threads:   threads.New(baseDir),
		Worktrees: worktree.New(0, 0),
		Providers: o.Providers,
		Agent:     native,
		AgentCfg:  agentCfg,
		Vault:     vaultStore,
		memory:    memory.New(sub("memory")),
		skills:    skills.NewRunner(sub("skills")),
		active:    map[string]context.CancelFunc{},
	}
	d.RPC = rpc.New(rpc.Options{
		Port: port, Host: host, Token: token,
		Threads: d.Threads, Worktrees: d.Worktrees, Vault: d.Vault,
		Providers: d.Providers, Skills: d.skills, Logger: o.Logger,
		OnStartTurn: d.startTurn,
		Agent:       &config.Handler{B: agentCfg},
		OnPauseThread: func(_ context.Context, threadID string) error {
			d.mu.Lock()
			cancel := d.active[threadID]
			d.mu.Unlock()
			if cancel != nil {
				cancel()
			}
			return nil
		},
		OnResumeThread: func(context.Context, string) error {
			return nil // ready for the next turn in the same session/worktree
		},
	})
	info, err := d.RPC.Start()
	if err != nil {
		return nil, err
	}
	d.Info = info
	d.connFile = filepath.Join(home, ConnectionFileName)
	if err := writeConnectionFile(d.connFile, info); err != nil && o.Logger != nil {
		o.Logger.Warn("could not write connection file", "err", err)
	}
	return d, nil
}

// ConnectionFileName is written to the Ripple home (0600) on start so the
// browser's ripple://settings/ai page can reach this daemon. It holds the
// per-launch bearer token, so it is owner-only and removed on Stop.
const ConnectionFileName = "orchestrator.json"

func writeConnectionFile(path string, info rpc.Info) error {
	b, err := json.Marshal(map[string]any{
		"url":   fmt.Sprintf("http://%s:%d", info.Host, info.Port),
		"token": info.Token,
		"pid":   os.Getpid(),
	})
	if err != nil {
		return err
	}
	if err := os.MkdirAll(filepath.Dir(path), 0o700); err != nil {
		return err
	}
	tmp := path + ".tmp"
	if err := os.WriteFile(tmp, b, 0o600); err != nil {
		return err
	}
	return os.Rename(tmp, path)
}

// Stop shuts the daemon down gracefully.
func (d *Daemon) Stop(ctx context.Context) error {
	if d.connFile != "" {
		// Only remove it if it is still ours (another daemon may have started).
		if b, err := os.ReadFile(d.connFile); err == nil {
			var c struct {
				Token string `json:"token"`
			}
			if json.Unmarshal(b, &c) == nil && c.Token == d.Info.Token {
				_ = os.Remove(d.connFile)
			}
		}
	}
	return d.RPC.Stop(ctx)
}

func (d *Daemon) startTurn(ctx context.Context, p rpc.StartTurnParams) error {
	thread, ok, err := d.Threads.GetThread(p.ThreadID)
	if err != nil {
		return err
	}
	if !ok {
		return fmt.Errorf("Thread not found: %s", p.ThreadID)
	}
	providerID := p.Provider
	if providerID == "" {
		providerID = thread.Provider
	}
	adapter, err := d.Providers.Get(providerID)
	if err != nil {
		return err
	}
	cwd := thread.WorktreePath
	if cwd == "" {
		cwd = thread.RepoPath
	}
	model := p.Model
	if model == "" {
		model = thread.Model
	}

	checkpoint, cpErr := d.Worktrees.CreateCheckpoint(ctx, cwd, p.ThreadID, "pre-turn")

	events, err := d.Threads.GetEvents(p.ThreadID)
	if err != nil {
		return err
	}
	var (
		emitMu sync.Mutex
		last   *string
	)
	if n := len(events); n > 0 {
		last = types.Ptr(events[n-1].ID)
	}
	// emit chains every event to the previous one, serialized so concurrent
	// provider streams cannot fork the parentId chain.
	emit := func(evt types.AgentEvent) error {
		emitMu.Lock()
		defer emitMu.Unlock()
		if evt.ParentID == nil {
			evt.ParentID = last
		}
		evt.ThreadID = p.ThreadID
		saved, err := d.Threads.AppendEvent(evt)
		if err != nil {
			return err
		}
		last = types.Ptr(saved.ID)
		d.RPC.BroadcastEvent(saved)
		return nil
	}
	parent := func() *string {
		emitMu.Lock()
		defer emitMu.Unlock()
		return last
	}

	_, prompt := d.skills.Resolve(p.Prompt, cwd)
	memFiles, err := d.memory.LoadAll(cwd)
	if err != nil {
		return err
	}
	systemContext := memory.FormatForPrompt(memFiles, memory.DefaultMaxChars)

	start := types.AgentEvent{
		Type: types.EventTurnStart, Provider: providerID, Model: model, Prompt: types.Ptr(prompt),
	}
	if cpErr == nil {
		start.CheckpointID = checkpoint.CheckpointID
	}
	if err := emit(start); err != nil {
		return err
	}

	turnCtx, cancel := context.WithCancel(ctx)
	d.mu.Lock()
	d.active[p.ThreadID] = cancel
	d.mu.Unlock()
	defer func() {
		cancel()
		d.mu.Lock()
		delete(d.active, p.ThreadID)
		d.mu.Unlock()
	}()

	var (
		emitErr error
		usage   *types.Usage
		usageMu sync.Mutex
	)
	runErr := adapter.RunTurn(turnCtx, providers.RunInput{
		ThreadID: p.ThreadID, ParentID: parent(), Prompt: prompt, Cwd: cwd,
		Model: model, SystemContext: systemContext,
		AwaitApproval: d.RPC.RequestApproval,
		ReportUsage: func(u types.Usage) {
			usageMu.Lock()
			defer usageMu.Unlock()
			if usage == nil {
				usage = &types.Usage{}
			}
			usage.InputTokens += u.InputTokens
			usage.OutputTokens += u.OutputTokens
			if u.CachedTokens != nil {
				usage.CachedTokens = types.Ptr(*u.CachedTokens + deref(usage.CachedTokens))
			}
		},
		OnEvent: func(e types.AgentEvent) {
			e.ParentID = nil // re-chain onto the latest event
			if err := emit(e); err != nil && emitErr == nil {
				emitErr = err
			}
		},
	})

	// Persist the completion even if the daemon context was cancelled.
	doneCtx := context.WithoutCancel(ctx)
	usageMu.Lock()
	finalUsage := usage
	usageMu.Unlock()
	if runErr != nil {
		return emit(types.AgentEvent{Type: types.EventTurnCompleted, Error: runErr.Error(), Usage: finalUsage})
	}
	if err := emit(types.AgentEvent{
		Type: types.EventTurnCompleted, DiffSummary: d.Worktrees.DiffSummary(doneCtx, cwd), Usage: finalUsage,
	}); err != nil {
		return err
	}
	if emitErr != nil {
		return errors.Join(errors.New("failed to persist provider event"), emitErr)
	}
	return nil
}

func deref(p *int) int {
	if p == nil {
		return 0
	}
	return *p
}
