package tools

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"strings"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/ripplewright"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/vault"
)

// TodoItem is one plan step.
type TodoItem = types.TodoItem

// TodoWrite lets the model keep a visible plan.
type TodoWrite struct{}

func (TodoWrite) Kind() Kind { return KindRead }
func (TodoWrite) Spec() llm.ToolSpec {
	return spec("todo_write", "Replace the task plan shown to the user. Use for multi-step work: keep one item in_progress and mark items done as you finish them.",
		`{"type":"object","properties":{"todos":{"type":"array","items":{"type":"object","properties":{"content":{"type":"string"},"status":{"type":"string","enum":["pending","in_progress","done"]}},"required":["content","status"]}}},"required":["todos"]}`)
}

func (TodoWrite) Run(_ context.Context, env *Env, args json.RawMessage) (string, error) {
	var a struct {
		Todos []TodoItem `json:"todos"`
	}
	if err := decode(args, &a); err != nil {
		return "", err
	}
	done := 0
	for i := range a.Todos {
		if a.Todos[i].Status == "completed" {
			a.Todos[i].Status = "done"
		}
		if a.Todos[i].Status == "done" {
			done++
		}
	}
	if env != nil && env.OnTodo != nil {
		env.OnTodo(a.Todos)
	}
	return fmt.Sprintf("Plan updated (%d/%d done).", done, len(a.Todos)), nil
}

// PageSource lazily provides the agent's browser tab.
type PageSource interface {
	Page(ctx context.Context) (*ripplewright.Page, error)
}

// Browser bundles the four browser tools over one PageSource.
type Browser struct {
	Pages PageSource
	Vault *vault.Bridge // optional; enables act:fill_credential
}

// Tools returns the browser tool set.
func (b Browser) Tools() []Tool {
	return []Tool{browserSnapshot{b}, browserAct{b}, browserEval{b}, browserStatus{b}}
}

func (b Browser) page(ctx context.Context) (*ripplewright.Page, error) {
	if b.Pages == nil {
		return nil, errors.New("no browser is connected to the orchestrator")
	}
	return b.Pages.Page(ctx)
}

func formatted(p *ripplewright.Page, s string) (string, error) {
	out, err := p.FormatOutput(s)
	if err != nil {
		return "", err
	}
	return out.Output, nil
}

type browserSnapshot struct{ b Browser }

func (browserSnapshot) Kind() Kind { return KindRead }
func (browserSnapshot) Spec() llm.ToolSpec {
	return spec("browser_snapshot", "Capture the current page as a compact accessibility tree. Interactive elements carry refs like [f0:e3] for browser_act. Refs expire after navigation or a new snapshot.",
		`{"type":"object","properties":{}}`)
}

func (t browserSnapshot) Run(ctx context.Context, _ *Env, _ json.RawMessage) (string, error) {
	p, err := t.b.page(ctx)
	if err != nil {
		return "", err
	}
	s, err := p.Snapshot(ctx)
	if err != nil {
		return "", err
	}
	return formatted(p, s.Text)
}

type browserAct struct{ b Browser }

func (browserAct) Kind() Kind { return KindBrowser }
func (t browserAct) Spec() llm.ToolSpec {
	actions := `"goto","click","fill","select","press","back"`
	desc := "Act on the page: goto {url}; click {ref}; fill {ref,value} (types into a field); select {ref,value}; press {key} (e.g. Enter); back. Returns a fresh snapshot."
	if t.b.Vault != nil {
		actions += `,"fill_credential"`
		desc += " fill_credential {ref,item_id,field} blind-fills a saved login from Blink Vault (the secret is never shown to you)."
	}
	return spec("browser_act", desc, `{"type":"object","properties":{"action":{"type":"string","enum":[`+actions+`]},"ref":{"type":"string"},"value":{"type":"string"},"url":{"type":"string"},"key":{"type":"string"},"item_id":{"type":"string"},"field":{"type":"string","enum":["password","username","totp"]}},"required":["action"]}`)
}

func (t browserAct) Run(ctx context.Context, _ *Env, args json.RawMessage) (string, error) {
	var a struct {
		Action, Ref, Value, URL, Key string
		ItemID                       string `json:"item_id"`
		Field                        string
	}
	if err := decode(args, &a); err != nil {
		return "", err
	}
	p, err := t.b.page(ctx)
	if err != nil {
		return "", err
	}
	note := ""
	switch a.Action {
	case "goto":
		u := a.URL
		if u == "" {
			u = a.Value
		}
		if u == "" {
			return "", errors.New("goto needs url")
		}
		if !strings.Contains(u, "://") && !strings.HasPrefix(u, "about:") {
			u = "https://" + u
		}
		err = p.Goto(ctx, u)
		if err == nil {
			_, _ = p.Evaluate(ctx, `new Promise(r => { if (document.readyState === 'complete') r(); else addEventListener('load', () => r(), {once:true}); setTimeout(r, 8000); })`)
		}
	case "click":
		err = p.ClickRef(ctx, a.Ref)
	case "fill":
		err = p.FillRef(ctx, a.Ref, a.Value)
	case "select":
		err = p.SelectRef(ctx, a.Ref, a.Value)
	case "press":
		key := a.Key
		if key == "" {
			key = a.Value
		}
		_, err = p.Evaluate(ctx, `(() => { const el = document.activeElement || document.body; for (const type of ['keydown','keypress','keyup']) el.dispatchEvent(new KeyboardEvent(type, {key: `+jsutil.Stringify(key)+`, bubbles: true})); if (`+jsutil.Stringify(key)+` === 'Enter' && el.form) el.form.requestSubmit ? el.form.requestSubmit() : el.form.submit(); })()`)
	case "back":
		_, err = p.Evaluate(ctx, `history.back()`)
	case "fill_credential":
		if t.b.Vault == nil {
			return "", errors.New("Blink Vault is not available")
		}
		res, ferr := t.b.Vault.Fill(ctx, a.Ref, a.ItemID, vault.Field(a.Field))
		err = ferr
		if res.Warning != "" {
			note = "\nWARNING: " + res.Warning
		}
	default:
		return "", fmt.Errorf("unknown action %q", a.Action)
	}
	if err != nil {
		return "", err
	}
	s, err := p.Snapshot(ctx)
	if err != nil {
		return formatted(p, "Done ("+a.Action+"). Snapshot failed: "+err.Error())
	}
	return formatted(p, "Done ("+a.Action+")."+note+"\n"+s.Text)
}

type browserEval struct{ b Browser }

func (browserEval) Kind() Kind { return KindBrowser }
func (browserEval) Spec() llm.ToolSpec {
	return spec("browser_eval", "Evaluate a JavaScript expression in the page and return its JSON value. Use for reading data or state the snapshot doesn't show.",
		`{"type":"object","properties":{"expression":{"type":"string"}},"required":["expression"]}`)
}

func (t browserEval) Run(ctx context.Context, _ *Env, args json.RawMessage) (string, error) {
	var a struct{ Expression string }
	if err := decode(args, &a); err != nil {
		return "", err
	}
	p, err := t.b.page(ctx)
	if err != nil {
		return "", err
	}
	raw, err := p.Evaluate(ctx, a.Expression)
	if err != nil {
		return "", err
	}
	if len(raw) == 0 {
		return formatted(p, "undefined")
	}
	return formatted(p, string(raw))
}

type browserStatus struct{ b Browser }

func (browserStatus) Kind() Kind { return KindRead }
func (browserStatus) Spec() llm.ToolSpec {
	return spec("browser_status", "Recent console errors and network requests (status codes, redacted headers) for the agent tab.",
		`{"type":"object","properties":{}}`)
}

func (t browserStatus) Run(ctx context.Context, _ *Env, _ json.RawMessage) (string, error) {
	p, err := t.b.page(ctx)
	if err != nil {
		return "", err
	}
	var b strings.Builder
	errs := p.Errors()
	fmt.Fprintf(&b, "Console errors (%d):\n", len(errs))
	for _, e := range errs[max(0, len(errs)-20):] {
		fmt.Fprintf(&b, "  [%s] %s\n", e.Level, e.Text)
	}
	reqs := p.Requests()
	fmt.Fprintf(&b, "Requests (last %d):\n", min(len(reqs), 30))
	for _, r := range reqs[max(0, len(reqs)-30):] {
		st := "…"
		if r.Status != nil {
			st = fmt.Sprint(*r.Status)
		}
		fmt.Fprintf(&b, "  %s %s %s\n", st, r.Method, r.URL)
	}
	return formatted(p, b.String())
}
