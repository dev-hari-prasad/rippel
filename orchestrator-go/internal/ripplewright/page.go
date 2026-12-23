// Package ripplewright is the Playwright-flavoured browser automation surface
// agents drive over multiplexed CDP: compact snapshots with generation-scoped
// refs, trusted input, OOPIF routing, redacted network logs, browser signals,
// and a sandboxed JS REPL.
package ripplewright

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/cdp"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
)

func itoa(i int) string { return strconv.Itoa(i) }

// RefStaleError reports a ref from an outdated snapshot generation.
type RefStaleError struct {
	Ref                    string
	ExpectedGen, ActualGen int
}

// Code is the stable machine-readable error code.
func (e *RefStaleError) Code() string { return "browser_ref_stale" }

func (e *RefStaleError) Error() string {
	return fmt.Sprintf(`browser_ref_stale: ref "%s" belongs to generation %d, current generation is %d. Run page.snapshot() again.`,
		e.Ref, e.ExpectedGen, e.ActualGen)
}

// NetworkLogEntry is a captured request with sensitive headers redacted.
type NetworkLogEntry struct {
	RequestID string            `json:"requestId"`
	URL       string            `json:"url"`
	Method    string            `json:"method"`
	Status    *int              `json:"status,omitempty"`
	Headers   map[string]string `json:"headers"`
	Timestamp int64             `json:"timestamp"`
}

// ConsoleError is a console.error call or uncaught exception.
type ConsoleError struct {
	Level     string `json:"level"`
	Text      string `json:"text"`
	URL       string `json:"url,omitempty"`
	Timestamp int64  `json:"timestamp"`
}

// Output is a tool result, possibly offloaded to an artifact file.
type Output struct {
	Output       string `json:"output"`
	ArtifactPath string `json:"artifactPath,omitempty"`
}

var redactedHeaders = map[string]bool{
	"authorization": true, "cookie": true, "set-cookie": true,
	"x-api-key": true, "x-auth-token": true, "proxy-authorization": true,
}

// RedactHeaders replaces credential-bearing header values with [REDACTED].
func RedactHeaders(h map[string]any) map[string]string {
	out := make(map[string]string, len(h))
	for k, v := range h {
		if redactedHeaders[strings.ToLower(k)] {
			out[k] = "[REDACTED]"
			continue
		}
		switch s := v.(type) {
		case nil:
			out[k] = ""
		case string:
			out[k] = s
		default:
			out[k] = jsutil.Stringify(s)
		}
	}
	return out
}

// Options configures a Page.
type Options struct {
	CDP         cdp.Transport
	SessionID   string // "" = root target
	ArtifactDir string // default ~/.ripple/artifacts
	DownloadDir string // default ~/.ripple/downloads
	RingSize    int    // default 100
}

// Page drives one top-level target.
type Page struct {
	cdp         cdp.Transport
	sessionID   string
	artifactDir string
	downloadDir string
	ringSize    int

	initOnce sync.Once
	initErr  error

	mu            sync.Mutex
	generation    int
	last          *Snapshot
	frameSessions map[string]string
	errs          []ConsoleError
	requests      []NetworkLogEntry
	signals       []types.BrowserSignal
	pendingFiles  []string
	offs          []func()
}

// NewPage constructs a Page; call methods directly (Init is lazy).
func NewPage(o Options) *Page {
	home, _ := os.UserHomeDir()
	if o.ArtifactDir == "" {
		o.ArtifactDir = filepath.Join(home, ".ripple", "artifacts")
	}
	if o.DownloadDir == "" {
		o.DownloadDir = filepath.Join(home, ".ripple", "downloads")
	}
	if o.RingSize <= 0 {
		o.RingSize = 100
	}
	return &Page{
		cdp: o.CDP, sessionID: o.SessionID,
		artifactDir: o.ArtifactDir, downloadDir: o.DownloadDir, ringSize: o.RingSize,
		frameSessions: map[string]string{},
	}
}

// CDP exposes the underlying transport.
func (p *Page) CDP() cdp.Transport { return p.cdp }

// SessionID is the page's root session id.
func (p *Page) SessionID() string { return p.sessionID }

func (p *Page) send(ctx context.Context, method string, params any, session string) (json.RawMessage, error) {
	return p.cdp.Send(ctx, method, params, session)
}

// parallel runs fns concurrently and returns the first error (in index order).
func parallel(fns ...func() error) error {
	errs := make([]error, len(fns))
	var wg sync.WaitGroup
	for i, fn := range fns {
		wg.Add(1)
		go func() {
			defer wg.Done()
			errs[i] = fn()
		}()
	}
	wg.Wait()
	for _, e := range errs {
		if e != nil {
			return e
		}
	}
	return nil
}

// Init enables domains and subscribes to browser events. Idempotent.
func (p *Page) Init(ctx context.Context) error {
	p.initOnce.Do(func() { p.initErr = p.init(ctx) })
	return p.initErr
}

func (p *Page) init(ctx context.Context) error {
	enable := func(m string) func() error {
		return func() error { _, err := p.send(ctx, m, nil, p.sessionID); return err }
	}
	if err := parallel(enable("Page.enable"), enable("Runtime.enable"), enable("Network.enable"),
		enable("DOM.enable"), enable("Accessibility.enable")); err != nil {
		return err
	}
	_, _ = p.send(ctx, "Page.setInterceptFileChooserDialog", map[string]any{"enabled": true}, p.sessionID)
	if err := os.MkdirAll(p.downloadDir, 0o755); err != nil {
		return fmt.Errorf("create download dir: %w", err)
	}
	_, _ = p.send(ctx, "Browser.setDownloadBehavior", map[string]any{
		"behavior": "allowAndName", "downloadPath": p.downloadDir, "eventsEnabled": true,
	}, p.sessionID)

	on := func(method string, h cdp.Handler) { p.offs = append(p.offs, p.cdp.On(method, h)) }

	on("Runtime.consoleAPICalled", func(raw json.RawMessage, _ string) {
		var e struct {
			Type string `json:"type"`
			Args []struct {
				Value       any    `json:"value"`
				Description string `json:"description"`
			} `json:"args"`
		}
		if json.Unmarshal(raw, &e) != nil || e.Type != "error" {
			return
		}
		parts := make([]string, len(e.Args))
		for i, a := range e.Args {
			switch {
			case a.Value != nil:
				if s, ok := a.Value.(string); ok {
					parts[i] = s
				} else {
					parts[i] = jsutil.Stringify(a.Value)
				}
			default:
				parts[i] = a.Description
			}
		}
		text := strings.Join(parts, " ")
		p.pushError(ConsoleError{Level: "error", Text: text, Timestamp: jsutil.NowMillis()})
		p.PushSignal(types.SignalConsoleError, text, "")
	})
	on("Runtime.exceptionThrown", func(raw json.RawMessage, _ string) {
		var e struct {
			ExceptionDetails *struct {
				Text string `json:"text"`
				URL  string `json:"url"`
			} `json:"exceptionDetails"`
		}
		_ = json.Unmarshal(raw, &e)
		text, u := "Uncaught exception", ""
		if e.ExceptionDetails != nil {
			if e.ExceptionDetails.Text != "" {
				text = e.ExceptionDetails.Text
			}
			u = e.ExceptionDetails.URL
		}
		p.pushError(ConsoleError{Level: "exception", Text: text, URL: u, Timestamp: jsutil.NowMillis()})
		p.PushSignal(types.SignalConsoleError, text, u)
	})
	on("Network.requestWillBeSent", func(raw json.RawMessage, _ string) {
		var e struct {
			RequestID string `json:"requestId"`
			Request   struct {
				URL     string         `json:"url"`
				Method  string         `json:"method"`
				Headers map[string]any `json:"headers"`
			} `json:"request"`
		}
		if json.Unmarshal(raw, &e) != nil {
			return
		}
		p.pushRequest(NetworkLogEntry{
			RequestID: e.RequestID, URL: e.Request.URL, Method: e.Request.Method,
			Headers: RedactHeaders(e.Request.Headers), Timestamp: jsutil.NowMillis(),
		})
	})
	on("Network.responseReceived", func(raw json.RawMessage, _ string) {
		var e struct {
			RequestID string `json:"requestId"`
			Response  struct {
				Status int `json:"status"`
			} `json:"response"`
		}
		if json.Unmarshal(raw, &e) != nil {
			return
		}
		p.mu.Lock()
		for i := range p.requests {
			if p.requests[i].RequestID == e.RequestID {
				st := e.Response.Status
				p.requests[i].Status = &st
				break
			}
		}
		p.mu.Unlock()
	})
	on("Page.javascriptDialogOpening", func(raw json.RawMessage, _ string) {
		var e struct {
			Type    string `json:"type"`
			Message string `json:"message"`
		}
		_ = json.Unmarshal(raw, &e)
		typ := e.Type
		if typ == "" {
			typ = "alert"
		}
		p.PushSignal(types.SignalDialog, typ+": "+e.Message, "")
		// Non-blocking guard: dismiss automatically so CDP never hangs.
		go func() {
			ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
			defer cancel()
			_, _ = p.send(ctx, "Page.handleJavaScriptDialog", map[string]any{"accept": e.Type != "confirm"}, p.sessionID)
		}()
	})
	on("Page.fileChooserOpened", func(raw json.RawMessage, _ string) {
		var e struct {
			BackendNodeID *int `json:"backendNodeId"`
		}
		_ = json.Unmarshal(raw, &e)
		p.mu.Lock()
		files := p.pendingFiles
		if len(files) == 0 || e.BackendNodeID == nil {
			p.mu.Unlock()
			return
		}
		p.pendingFiles = nil
		p.mu.Unlock()
		go func() {
			ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
			defer cancel()
			_, _ = p.send(ctx, "DOM.setFileInputFiles", map[string]any{"files": files, "backendNodeId": *e.BackendNodeID}, p.sessionID)
		}()
	})
	on("Page.windowOpen", func(raw json.RawMessage, _ string) {
		var e struct {
			URL string `json:"url"`
		}
		_ = json.Unmarshal(raw, &e)
		p.PushSignal(types.SignalPopup, "Popup opened: "+e.URL, e.URL)
	})
	on("Browser.downloadWillBegin", func(raw json.RawMessage, _ string) {
		var e struct {
			SuggestedFilename string `json:"suggestedFilename"`
			URL               string `json:"url"`
		}
		_ = json.Unmarshal(raw, &e)
		name := e.SuggestedFilename
		if name == "" {
			name = e.URL
		}
		p.PushSignal(types.SignalDownload, "Download started: "+name, e.URL)
	})
	return nil
}

// Close unsubscribes from CDP events.
func (p *Page) Close() {
	p.mu.Lock()
	offs := p.offs
	p.offs = nil
	p.mu.Unlock()
	for _, off := range offs {
		off()
	}
}

func (p *Page) pushError(e ConsoleError) {
	p.mu.Lock()
	defer p.mu.Unlock()
	p.errs = append(p.errs, e)
	if len(p.errs) > p.ringSize {
		p.errs = p.errs[1:]
	}
}

func (p *Page) pushRequest(e NetworkLogEntry) {
	p.mu.Lock()
	defer p.mu.Unlock()
	p.requests = append(p.requests, e)
	if len(p.requests) > p.ringSize {
		p.requests = p.requests[1:]
	}
}

// PushSignal queues a browser signal for the next tool output footer.
func (p *Page) PushSignal(t types.BrowserSignalType, detail, url string) {
	p.mu.Lock()
	defer p.mu.Unlock()
	p.signals = append(p.signals, types.BrowserSignal{Type: t, Detail: detail, URL: url, Timestamp: jsutil.NowMillis()})
}

// ConsumeSignalsFooter drains queued signals into a "[signals] …" footer.
func (p *Page) ConsumeSignalsFooter() string {
	p.mu.Lock()
	batch := p.signals
	p.signals = nil
	p.mu.Unlock()
	if len(batch) == 0 {
		return ""
	}
	parts := make([]string, len(batch))
	for i, s := range batch {
		parts[i] = string(s.Type) + ": " + s.Detail
	}
	return "\n[signals] " + strings.Join(parts, " | ")
}

// Errors returns a copy of the console error ring buffer.
func (p *Page) Errors() []ConsoleError {
	p.mu.Lock()
	defer p.mu.Unlock()
	return append([]ConsoleError{}, p.errs...)
}

// Requests returns a copy of the network ring buffer.
func (p *Page) Requests() []NetworkLogEntry {
	p.mu.Lock()
	defer p.mu.Unlock()
	out := make([]NetworkLogEntry, len(p.requests))
	copy(out, p.requests)
	return out
}

// SetNextUploadFiles arms the next file chooser.
func (p *Page) SetNextUploadFiles(files []string) {
	p.mu.Lock()
	p.pendingFiles = append([]string(nil), files...)
	p.mu.Unlock()
}

// Goto navigates and invalidates existing refs.
func (p *Page) Goto(ctx context.Context, url string) error {
	if err := p.Init(ctx); err != nil {
		return err
	}
	p.mu.Lock()
	p.generation++
	p.mu.Unlock()
	_, err := p.send(ctx, "Page.navigate", map[string]any{"url": url}, p.sessionID)
	return err
}

type frameCapture struct {
	frameID string
	nodes   []RawAXNode
	dom     map[int]DOMMeta
	mfa     bool
}

type domSnapshot struct {
	Documents []struct {
		Nodes *struct {
			BackendNodeID []int   `json:"backendNodeId"`
			NodeName      []int   `json:"nodeName"`
			Attributes    [][]int `json:"attributes"`
			IsClickable   *struct {
				Index []int `json:"index"`
			} `json:"isClickable"`
		} `json:"nodes"`
		Layout *struct {
			NodeIndex []int       `json:"nodeIndex"`
			Bounds    [][]float64 `json:"bounds"`
		} `json:"layout"`
	} `json:"documents"`
	Strings []string `json:"strings"`
}

func (p *Page) captureFrame(ctx context.Context, frameID, session string) (frameCapture, error) {
	if session != p.sessionID {
		_ = parallel(
			func() error { _, _ = p.send(ctx, "Accessibility.enable", nil, session); return nil },
			func() error { _, _ = p.send(ctx, "DOM.enable", nil, session); return nil },
		)
	}
	var (
		ax struct {
			Nodes []RawAXNode `json:"nodes"`
		}
		dom domSnapshot
	)
	err := parallel(
		func() error {
			raw, err := p.send(ctx, "Accessibility.getFullAXTree", nil, session)
			if err != nil {
				return err
			}
			return json.Unmarshal(raw, &ax)
		},
		func() error {
			raw, err := p.send(ctx, "DOMSnapshot.captureSnapshot",
				map[string]any{"computedStyles": []string{}, "includeDOMRects": true}, session)
			if err == nil {
				_ = json.Unmarshal(raw, &dom)
			}
			return nil // DOM metadata is best-effort
		},
	)
	if err != nil {
		return frameCapture{}, err
	}

	fc := frameCapture{frameID: frameID, nodes: ax.Nodes, dom: map[int]DOMMeta{}}
	str := func(i int) string {
		if i >= 0 && i < len(dom.Strings) {
			return dom.Strings[i]
		}
		return ""
	}
	if len(dom.Documents) > 0 && dom.Documents[0].Nodes != nil && dom.Documents[0].Nodes.BackendNodeID != nil {
		doc := dom.Documents[0]
		clickable := map[int]bool{}
		if doc.Nodes.IsClickable != nil {
			for _, i := range doc.Nodes.IsClickable.Index {
				clickable[i] = true
			}
		}
		bounds := map[int][]float64{}
		if doc.Layout != nil {
			for i, idx := range doc.Layout.NodeIndex {
				if i < len(doc.Layout.Bounds) && doc.Layout.Bounds[i] != nil {
					bounds[idx] = doc.Layout.Bounds[i]
				}
			}
		}
		for idx, backendID := range doc.Nodes.BackendNodeID {
			tag := ""
			if idx < len(doc.Nodes.NodeName) {
				tag = str(doc.Nodes.NodeName[idx])
			}
			var attrs []int
			if idx < len(doc.Nodes.Attributes) {
				attrs = doc.Nodes.Attributes[idx]
			}
			inputType := ""
			for i := 0; i+1 < len(attrs); i += 2 {
				name := strings.ToLower(str(attrs[i]))
				val := str(attrs[i+1])
				if name == "type" {
					inputType = val
				} else if name == "autocomplete" && strings.EqualFold(val, "one-time-code") {
					fc.mfa = true
				}
			}
			m := DOMMeta{BackendDOMNodeID: backendID, TagName: tag, InputType: inputType, Clickable: clickable[idx]}
			if b, ok := bounds[idx]; ok && len(b) >= 4 {
				m.Bounds = &Bounds{X: b[0], Y: b[1], Width: b[2], Height: b[3]}
			}
			fc.dom[backendID] = m
		}
	}
	return fc, nil
}

const metaExpr = `(() => ({
          url: location.href,
          title: document.title,
          webMcpTools: (navigator.modelContext && typeof navigator.modelContext.listTools === 'function')
            ? navigator.modelContext.listTools()
            : []
        }))()`

// Snapshot captures all frames (root + OOPIF children) and bumps the generation.
func (p *Page) Snapshot(ctx context.Context) (*Snapshot, error) {
	if err := p.Init(ctx); err != nil {
		return nil, err
	}
	type spec struct{ frameID, session string }
	specs := []spec{{"f0", p.sessionID}}
	for i, c := range p.cdp.ChildSessions() {
		specs = append(specs, spec{"f" + itoa(i+1), c.SessionID})
	}

	p.mu.Lock()
	p.generation++
	gen := p.generation
	p.frameSessions = map[string]string{}
	for _, s := range specs {
		p.frameSessions[s.frameID] = s.session
	}
	p.mu.Unlock()

	frames := make([]frameCapture, len(specs))
	var meta struct {
		URL         string       `json:"url"`
		Title       string       `json:"title"`
		WebMCPTools []WebMCPTool `json:"webMcpTools"`
	}
	fns := make([]func() error, 0, len(specs)+1)
	for i, s := range specs {
		fns = append(fns, func() error {
			fc, err := p.captureFrame(ctx, s.frameID, s.session)
			frames[i] = fc
			return err
		})
	}
	fns = append(fns, func() error {
		if err := p.EvaluateInto(ctx, metaExpr, &meta); err != nil {
			meta.URL, meta.Title, meta.WebMCPTools = "", "", nil
		}
		return nil
	})
	if err := parallel(fns...); err != nil {
		return nil, err
	}

	for _, f := range frames {
		if f.mfa {
			p.PushSignal(types.SignalMFADetected, "One-time MFA / 2FA code input detected on page", meta.URL)
			break
		}
	}
	inputs := make([]FrameInput, len(frames))
	for i, f := range frames {
		inputs[i] = FrameInput{FrameID: f.frameID, Nodes: f.nodes, DOMMeta: f.dom}
	}
	snap := BuildSnapshot(BuildParams{
		Generation: gen, URL: meta.URL, Title: meta.Title, Frames: inputs, WebMCPTools: meta.WebMCPTools,
	})
	p.mu.Lock()
	p.last = snap
	p.mu.Unlock()
	return snap, nil
}

// ResolveRef returns the ref entry if it belongs to the current generation.
func (p *Page) ResolveRef(ref string) (RefEntry, error) {
	p.mu.Lock()
	defer p.mu.Unlock()
	if p.last == nil {
		return RefEntry{}, &RefStaleError{Ref: ref, ExpectedGen: -1, ActualGen: p.generation}
	}
	if p.last.Generation != p.generation {
		return RefEntry{}, &RefStaleError{Ref: ref, ExpectedGen: p.last.Generation, ActualGen: p.generation}
	}
	e, ok := p.last.refs[ref]
	if !ok {
		return RefEntry{}, &RefStaleError{Ref: ref, ExpectedGen: p.last.Generation, ActualGen: p.generation}
	}
	return e, nil
}

func (p *Page) sessionFor(e RefEntry) string {
	p.mu.Lock()
	defer p.mu.Unlock()
	if s, ok := p.frameSessions[e.FrameID]; ok {
		return s
	}
	return p.sessionID
}

func (p *Page) refCenter(ctx context.Context, e RefEntry) (float64, float64, error) {
	if b := e.Bounds; b != nil && b.Width > 0 && b.Height > 0 {
		return b.X + b.Width/2, b.Y + b.Height/2, nil
	}
	if e.BackendDOMNodeID != nil {
		raw, err := p.send(ctx, "DOM.getBoxModel", map[string]any{"backendNodeId": *e.BackendDOMNodeID}, p.sessionFor(e))
		if err != nil {
			return 0, 0, err
		}
		var box struct {
			Model *struct {
				Content []float64 `json:"content"`
			} `json:"model"`
		}
		if json.Unmarshal(raw, &box) == nil && box.Model != nil && len(box.Model.Content) >= 6 {
			c := box.Model.Content
			return (c[0] + c[4]) / 2, (c[1] + c[5]) / 2, nil
		}
	}
	return 0, 0, fmt.Errorf("Unable to compute coordinates for ref %s", e.Ref)
}

// ClickRef dispatches a trusted mouse move/press/release at the ref center.
func (p *Page) ClickRef(ctx context.Context, ref string) error {
	e, err := p.ResolveRef(ref)
	if err != nil {
		return err
	}
	session := p.sessionFor(e)
	x, y, err := p.refCenter(ctx, e)
	if err != nil {
		return err
	}
	for _, ev := range []map[string]any{
		{"type": "mouseMoved", "x": x, "y": y},
		{"type": "mousePressed", "x": x, "y": y, "button": "left", "clickCount": 1},
		{"type": "mouseReleased", "x": x, "y": y, "button": "left", "clickCount": 1},
	} {
		if _, err := p.send(ctx, "Input.dispatchMouseEvent", ev, session); err != nil {
			return err
		}
	}
	return nil
}

// FillRef focuses the ref and inserts text. The text is never logged or returned.
func (p *Page) FillRef(ctx context.Context, ref, text string) error {
	e, err := p.ResolveRef(ref)
	if err != nil {
		return err
	}
	session := p.sessionFor(e)
	if e.BackendDOMNodeID != nil {
		if _, err := p.send(ctx, "DOM.focus", map[string]any{"backendNodeId": *e.BackendDOMNodeID}, session); err != nil {
			return err
		}
	} else if err := p.ClickRef(ctx, ref); err != nil {
		return err
	}
	_, err = p.send(ctx, "Input.insertText", map[string]any{"text": text}, session)
	return err
}

// SelectRef sets a <select>/<input> value and fires input+change.
func (p *Page) SelectRef(ctx context.Context, ref, value string) error {
	e, err := p.ResolveRef(ref)
	if err != nil {
		return err
	}
	session := p.sessionFor(e)
	if e.BackendDOMNodeID == nil {
		return fmt.Errorf("Ref %s has no backendDOMNodeId", ref)
	}
	raw, err := p.send(ctx, "DOM.resolveNode", map[string]any{"backendNodeId": *e.BackendDOMNodeID}, session)
	if err != nil {
		return err
	}
	var res struct {
		Object *struct {
			ObjectID string `json:"objectId"`
		} `json:"object"`
	}
	_ = json.Unmarshal(raw, &res)
	if res.Object == nil || res.Object.ObjectID == "" {
		return fmt.Errorf("Could not resolve DOM node for ref %s", ref)
	}
	_, err = p.send(ctx, "Runtime.callFunctionOn", map[string]any{
		"objectId": res.Object.ObjectID,
		"functionDeclaration": `function(val) {
          this.value = val;
          this.dispatchEvent(new Event('input', { bubbles: true }));
          this.dispatchEvent(new Event('change', { bubbles: true }));
        }`,
		"arguments": []map[string]any{{"value": value}},
	}, session)
	return err
}

// Evaluate runs expression in the page and returns the by-value result
// (nil when undefined).
func (p *Page) Evaluate(ctx context.Context, expression string) (json.RawMessage, error) {
	raw, err := p.send(ctx, "Runtime.evaluate", map[string]any{
		"expression": expression, "returnByValue": true, "awaitPromise": true,
	}, p.sessionID)
	if err != nil {
		return nil, err
	}
	var res struct {
		Result *struct {
			Value json.RawMessage `json:"value"`
		} `json:"result"`
		ExceptionDetails *struct {
			Text string `json:"text"`
		} `json:"exceptionDetails"`
	}
	if err := json.Unmarshal(raw, &res); err != nil {
		return nil, fmt.Errorf("decode Runtime.evaluate: %w", err)
	}
	if res.ExceptionDetails != nil {
		msg := res.ExceptionDetails.Text
		if msg == "" {
			msg = "Evaluation error"
		}
		return nil, errors.New(msg)
	}
	if res.Result == nil {
		return nil, nil
	}
	return res.Result.Value, nil
}

// EvaluateInto evaluates and decodes the result into out.
func (p *Page) EvaluateInto(ctx context.Context, expression string, out any) error {
	raw, err := p.Evaluate(ctx, expression)
	if err != nil {
		return err
	}
	if len(raw) == 0 {
		return nil
	}
	return json.Unmarshal(raw, out)
}

// EvaluateString evaluates an expression expected to yield a string.
func (p *Page) EvaluateString(ctx context.Context, expression string) (string, error) {
	var s any
	if err := p.EvaluateInto(ctx, expression, &s); err != nil {
		return "", err
	}
	switch v := s.(type) {
	case nil:
		return "", nil
	case string:
		return v, nil
	default:
		return jsutil.Stringify(v), nil
	}
}

// Locator is a CSS-selector handle (evaluated in-page, untrusted events).
type Locator struct {
	p        *Page
	selector string
}

// Locator returns a handle for selector.
func (p *Page) Locator(selector string) Locator { return Locator{p, selector} }

func (l Locator) Click(ctx context.Context) error {
	_, err := l.p.Evaluate(ctx, "document.querySelector("+jsutil.Stringify(l.selector)+")?.click()")
	return err
}

func (l Locator) Fill(ctx context.Context, value string) error {
	_, err := l.p.Evaluate(ctx, `(() => {
            const el = document.querySelector(`+jsutil.Stringify(l.selector)+`);
            if (!el) throw new Error('Locator not found');
            el.focus();
            el.value = `+jsutil.Stringify(value)+`;
            el.dispatchEvent(new Event('input', { bubbles: true }));
            el.dispatchEvent(new Event('change', { bubbles: true }));
          })()`)
	return err
}

// TextContent returns the element text, or nil when absent.
func (l Locator) TextContent(ctx context.Context) (*string, error) {
	raw, err := l.p.Evaluate(ctx, "document.querySelector("+jsutil.Stringify(l.selector)+")?.textContent ?? null")
	if err != nil {
		return nil, err
	}
	var s *string
	if len(raw) > 0 {
		_ = json.Unmarshal(raw, &s)
	}
	return s, nil
}

// RefMatcher finds a ref lazily in the latest snapshot.
type RefMatcher struct {
	p    *Page
	find func() (RefEntry, error)
}

func (m RefMatcher) Ref() (string, error) {
	e, err := m.find()
	return e.Ref, err
}

func (m RefMatcher) Click(ctx context.Context) error {
	e, err := m.find()
	if err != nil {
		return err
	}
	return m.p.ClickRef(ctx, e.Ref)
}

func (m RefMatcher) Fill(ctx context.Context, text string) error {
	e, err := m.find()
	if err != nil {
		return err
	}
	return m.p.FillRef(ctx, e.Ref, text)
}

// GetByRole matches the first ref with role (and name substring, if given).
func (p *Page) GetByRole(role, name string) RefMatcher {
	return RefMatcher{p, func() (RefEntry, error) {
		p.mu.Lock()
		last := p.last
		p.mu.Unlock()
		if last == nil {
			return RefEntry{}, errors.New("Call page.snapshot() before getByRole()")
		}
		for _, e := range last.Refs() {
			if e.Role == role && (name == "" || strings.Contains(e.Name, name)) {
				return e, nil
			}
		}
		return RefEntry{}, fmt.Errorf("No element found for role=%s name=%s", role, name)
	}}
}

// GetByText matches the first ref whose name contains text.
func (p *Page) GetByText(text string) RefMatcher {
	return RefMatcher{p, func() (RefEntry, error) {
		p.mu.Lock()
		last := p.last
		p.mu.Unlock()
		if last == nil {
			return RefEntry{}, errors.New("Call page.snapshot() before getByText()")
		}
		for _, e := range last.Refs() {
			if strings.Contains(e.Name, text) {
				return e, nil
			}
		}
		return RefEntry{}, fmt.Errorf(`No element found containing text="%s"`, text)
	}}
}

// WaitForResponse polls the request log until pred matches a completed request.
func (p *Page) WaitForResponse(ctx context.Context, pred func(NetworkLogEntry) bool, timeout time.Duration) (NetworkLogEntry, error) {
	if timeout <= 0 {
		timeout = 10 * time.Second
	}
	deadline := time.NewTimer(timeout)
	defer deadline.Stop()
	tick := time.NewTicker(50 * time.Millisecond)
	defer tick.Stop()
	for {
		for _, r := range p.Requests() {
			if r.Status != nil && pred(r) {
				return r, nil
			}
		}
		select {
		case <-ctx.Done():
			return NetworkLogEntry{}, ctx.Err()
		case <-deadline.C:
			return NetworkLogEntry{}, fmt.Errorf("Timed out after %dms waiting for response", timeout.Milliseconds())
		case <-tick.C:
		}
	}
}

// ScreenshotResult is a PNG capture.
type ScreenshotResult struct {
	Base64   string `json:"base64"`
	SOMCount *int   `json:"somCount,omitempty"`
}

// Screenshot captures a PNG, optionally with a set-of-marks overlay.
func (p *Page) Screenshot(ctx context.Context, som bool) (ScreenshotResult, error) {
	var out ScreenshotResult
	p.mu.Lock()
	last := p.last
	p.mu.Unlock()
	if som && last != nil {
		type box struct {
			Ref string `json:"ref"`
			Bounds
		}
		boxes := []box{}
		for _, r := range last.Refs() {
			if r.Bounds != nil {
				boxes = append(boxes, box{r.Ref, *r.Bounds})
			}
		}
		n := len(boxes)
		out.SOMCount = &n
		_, _ = p.Evaluate(ctx, `(() => {
          const boxes = `+jsutil.Stringify(boxes)+`;
          const container = document.createElement('div');
          container.id = '__ripple_som_overlay__';
          container.style.cssText = 'position:fixed;inset:0;pointer-events:none;z-index:2147483647;';
          for (const b of boxes) {
            const tag = document.createElement('div');
            tag.textContent = b.ref;
            tag.style.cssText = 'position:fixed;left:' + b.x + 'px;top:' + b.y + 'px;border:2px solid #ef4444;background:rgba(239,68,68,0.12);color:#ef4444;font:bold 11px monospace;padding:1px 3px;';
            container.appendChild(tag);
          }
          document.body.appendChild(container);
        })()`)
	}
	raw, err := p.send(ctx, "Page.captureScreenshot", map[string]any{"format": "png"}, p.sessionID)
	if err != nil {
		return out, err
	}
	var res struct {
		Data string `json:"data"`
	}
	if err := json.Unmarshal(raw, &res); err != nil {
		return out, err
	}
	out.Base64 = res.Data
	if som {
		_, _ = p.Evaluate(ctx, `document.getElementById('__ripple_som_overlay__')?.remove()`)
	}
	return out, nil
}

// OutputInlineLimit is the max inline tool output size (bytes) before offload.
const OutputInlineLimit = 4096

// FormatOutput appends the signals footer and offloads outputs > 4 KB to an
// artifact file (mode 0600) so LLM context stays lean.
func (p *Page) FormatOutput(raw string) (Output, error) {
	footer := p.ConsumeSignalsFooter()
	size := jsutil.ByteLen(raw)
	if size <= OutputInlineLimit {
		return Output{Output: raw + footer}, nil
	}
	if err := os.MkdirAll(p.artifactDir, 0o755); err != nil {
		return Output{}, fmt.Errorf("create artifact dir: %w", err)
	}
	path := filepath.Join(p.artifactDir, fmt.Sprintf("ripple-out-%d.txt", jsutil.NowMillis()))
	if err := os.WriteFile(path, []byte(raw), 0o600); err != nil {
		return Output{}, fmt.Errorf("write artifact: %w", err)
	}
	preview := jsutil.Slice(raw, 1200)
	return Output{
		Output:       fmt.Sprintf("%s\n...[truncated; full %d bytes saved to %s]%s", preview, size, path, footer),
		ArtifactPath: path,
	}, nil
}
