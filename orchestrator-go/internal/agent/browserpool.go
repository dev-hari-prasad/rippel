package agent

import (
	"context"
	"encoding/json"
	"errors"
	"os"
	"sync"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/tools"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/cdp"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/ripplewright"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/vault"
)

// BrowserPool gives each thread its own agent tab, connecting lazily to the
// browser over the RippleLocalBridge socket (or RIPPLE_CDP_URL in dev).
type BrowserPool struct {
	// Connect returns a CDP transport; nil uses cdp.Client defaults.
	Connect     func(ctx context.Context) (cdp.Transport, error)
	Vault       *vault.Store // optional: enables blind credential fill
	ArtifactDir string
	DownloadDir string

	mu    sync.Mutex
	tr    cdp.Transport
	pages map[string]*ripplewright.Page
}

func (p *BrowserPool) connect(ctx context.Context) (cdp.Transport, error) {
	if p.Connect != nil {
		return p.Connect(ctx)
	}
	c := cdp.NewClient(30 * time.Second)
	if err := c.Connect(ctx, cdp.ConnectOptions{WSURL: os.Getenv("RIPPLE_CDP_URL")}); err != nil {
		return nil, errors.New("browser not reachable (is Ripple running?): " + err.Error())
	}
	return c, nil
}

// page returns (creating if needed) the thread's agent tab.
func (p *BrowserPool) page(ctx context.Context, threadID string) (*ripplewright.Page, error) {
	p.mu.Lock()
	defer p.mu.Unlock()
	if pg := p.pages[threadID]; pg != nil {
		return pg, nil
	}
	if p.tr == nil {
		tr, err := p.connect(ctx)
		if err != nil {
			return nil, err
		}
		p.tr, p.pages = tr, map[string]*ripplewright.Page{}
	}
	raw, err := p.tr.Send(ctx, "Target.createTarget", map[string]any{"url": "about:blank", "background": true}, "")
	if err != nil {
		p.reset()
		return nil, err
	}
	var created struct {
		TargetID string `json:"targetId"`
	}
	_ = json.Unmarshal(raw, &created)
	raw, err = p.tr.Send(ctx, "Target.attachToTarget", map[string]any{"targetId": created.TargetID, "flatten": true}, "")
	if err != nil {
		return nil, err
	}
	var attached struct {
		SessionID string `json:"sessionId"`
	}
	_ = json.Unmarshal(raw, &attached)
	pg := ripplewright.NewPage(ripplewright.Options{CDP: p.tr, SessionID: attached.SessionID, ArtifactDir: p.ArtifactDir, DownloadDir: p.DownloadDir})
	if err := pg.Init(ctx); err != nil {
		return nil, err
	}
	p.pages[threadID] = pg
	return pg, nil
}

func (p *BrowserPool) reset() {
	if p.tr != nil {
		_ = p.tr.Close()
	}
	p.tr, p.pages = nil, nil
}

// Close drops the connection (agent tabs stay open for the user).
func (p *BrowserPool) Close() {
	p.mu.Lock()
	defer p.mu.Unlock()
	p.reset()
}

type threadPages struct {
	pool     *BrowserPool
	threadID string
}

func (t threadPages) Page(ctx context.Context) (*ripplewright.Page, error) {
	return t.pool.page(ctx, t.threadID)
}

// lazyVaultPage defers tab creation until a fill actually happens.
type lazyVaultPage struct{ src threadPages }

func (l lazyVaultPage) get() (*ripplewright.Page, error) {
	return l.src.Page(context.Background())
}

func (l lazyVaultPage) EvaluateString(ctx context.Context, expr string) (string, error) {
	pg, err := l.src.Page(ctx)
	if err != nil {
		return "", err
	}
	return pg.EvaluateString(ctx, expr)
}

func (l lazyVaultPage) FillRef(ctx context.Context, ref, text string) error {
	pg, err := l.src.Page(ctx)
	if err != nil {
		return err
	}
	return pg.FillRef(ctx, ref, text)
}

func (l lazyVaultPage) ResolveRef(ref string) (ripplewright.RefEntry, error) {
	pg, err := l.get()
	if err != nil {
		return ripplewright.RefEntry{}, err
	}
	return pg.ResolveRef(ref)
}

// For returns the browser tools bound to a thread's tab. approve is asked
// before Vault fills that policy says need confirmation.
func (p *BrowserPool) For(threadID string, approve vault.ApprovalFunc) *tools.Browser {
	src := threadPages{p, threadID}
	b := &tools.Browser{Pages: src}
	if p.Vault != nil {
		b.Vault = vault.NewBridge(vault.BridgeOptions{Store: p.Vault, Page: lazyVaultPage{src}, RequestApproval: approve})
	}
	return b
}
