package ripplewright

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"os/exec"
	"strings"
	"time"

	"github.com/dop251/goja"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
)

// ReplTimeout mirrors the 15 s vm.runInNewContext timeout.
const ReplTimeout = 15 * time.Second

// Binding installs a global into the REPL runtime (e.g. `vault`, `computer`).
// It receives a helper to build Promise-returning functions.
type Binding func(vm *goja.Runtime, h *JSHelper) goja.Value

// JSHelper builds JS values whose Go work runs synchronously and settles a
// Promise, so `await page.x()` works without an event loop.
type JSHelper struct {
	vm  *goja.Runtime
	ctx context.Context
}

// Ctx is the REPL's cancellation context.
func (h *JSHelper) Ctx() context.Context { return h.ctx }

// FromJSON converts any JSON-encodable Go value into a plain JS value.
func (h *JSHelper) FromJSON(v any) goja.Value {
	if v == nil {
		return goja.Undefined()
	}
	if raw, ok := v.(json.RawMessage); ok {
		if len(raw) == 0 {
			return goja.Undefined()
		}
		var x any
		if err := json.Unmarshal(raw, &x); err != nil {
			return goja.Undefined()
		}
		v = x
	} else {
		b, err := jsutil.Marshal(v)
		if err != nil {
			return goja.Undefined()
		}
		var x any
		if err := json.Unmarshal(b, &x); err != nil {
			return goja.Undefined()
		}
		v = x
	}
	return h.vm.ToValue(v)
}

// Error builds a JS Error, copying a `code` for typed Go errors.
func (h *JSHelper) Error(err error) goja.Value {
	ctor := h.vm.Get("Error")
	obj, cerr := h.vm.New(ctor, h.vm.ToValue(err.Error()))
	if cerr != nil {
		return h.vm.ToValue(err.Error())
	}
	var stale *RefStaleError
	if errors.As(err, &stale) {
		_ = obj.Set("code", stale.Code())
		_ = obj.Set("name", "BrowserRefStaleError")
	}
	return obj
}

// Async wraps fn so it returns a Promise settled with fn's result.
func (h *JSHelper) Async(fn func(call goja.FunctionCall) (any, error)) func(goja.FunctionCall) goja.Value {
	return func(call goja.FunctionCall) goja.Value {
		promise, resolve, reject := h.vm.NewPromise()
		v, err := fn(call)
		if err != nil {
			_ = reject(h.Error(err))
		} else if gv, ok := v.(goja.Value); ok {
			_ = resolve(gv)
		} else {
			_ = resolve(h.FromJSON(v))
		}
		return h.vm.ToValue(promise)
	}
}

func argString(call goja.FunctionCall, i int) string {
	a := call.Argument(i)
	if goja.IsUndefined(a) || goja.IsNull(a) {
		return ""
	}
	return a.String()
}

func (h *JSHelper) object(fns map[string]func(goja.FunctionCall) goja.Value) *goja.Object {
	o := h.vm.NewObject()
	for k, f := range fns {
		_ = o.Set(k, f)
	}
	return o
}

func (h *JSHelper) refMatcher(m RefMatcher) *goja.Object {
	return h.object(map[string]func(goja.FunctionCall) goja.Value{
		"click": h.Async(func(goja.FunctionCall) (any, error) { return nil, m.Click(h.ctx) }),
		"fill": h.Async(func(c goja.FunctionCall) (any, error) {
			return nil, m.Fill(h.ctx, argString(c, 0))
		}),
		"ref": func(goja.FunctionCall) goja.Value {
			r, err := m.Ref()
			if err != nil {
				panic(h.Error(err))
			}
			return h.vm.ToValue(r)
		},
	})
}

func snapshotJS(s *Snapshot) map[string]any {
	refs := map[string]RefEntry{}
	for _, e := range s.Refs() {
		refs[e.Ref] = e
	}
	return map[string]any{
		"generation": s.Generation, "url": s.URL, "title": s.Title,
		"text": s.Text, "refs": refs, "webMcpTools": s.WebMCPTools,
	}
}

// pageObject exposes the Playwright-flavoured page API to JS.
func (h *JSHelper) pageObject(p *Page) *goja.Object {
	ctx := h.ctx
	return h.object(map[string]func(goja.FunctionCall) goja.Value{
		"goto": h.Async(func(c goja.FunctionCall) (any, error) {
			u := argString(c, 0)
			return map[string]any{"url": u}, p.Goto(ctx, u)
		}),
		"snapshot": h.Async(func(goja.FunctionCall) (any, error) {
			s, err := p.Snapshot(ctx)
			if err != nil {
				return nil, err
			}
			return snapshotJS(s), nil
		}),
		"clickRef": h.Async(func(c goja.FunctionCall) (any, error) { return nil, p.ClickRef(ctx, argString(c, 0)) }),
		"fillRef": h.Async(func(c goja.FunctionCall) (any, error) {
			return nil, p.FillRef(ctx, argString(c, 0), argString(c, 1))
		}),
		"selectRef": h.Async(func(c goja.FunctionCall) (any, error) {
			return nil, p.SelectRef(ctx, argString(c, 0), argString(c, 1))
		}),
		"evaluate": h.Async(func(c goja.FunctionCall) (any, error) {
			raw, err := p.Evaluate(ctx, argString(c, 0))
			if err != nil {
				return nil, err
			}
			return h.FromJSON(raw), nil
		}),
		"getErrors":   func(goja.FunctionCall) goja.Value { return h.FromJSON(p.Errors()) },
		"getRequests": func(goja.FunctionCall) goja.Value { return h.FromJSON(p.Requests()) },
		"setNextUploadFiles": func(c goja.FunctionCall) goja.Value {
			var files []string
			_ = h.vm.ExportTo(c.Argument(0), &files)
			p.SetNextUploadFiles(files)
			return goja.Undefined()
		},
		"screenshot": h.Async(func(c goja.FunctionCall) (any, error) {
			som := false
			if o, ok := c.Argument(0).(*goja.Object); ok {
				som = o.Get("som") != nil && o.Get("som").ToBoolean()
			}
			return p.Screenshot(ctx, som)
		}),
		"waitForResponse": h.Async(func(c goja.FunctionCall) (any, error) {
			pred, ok := goja.AssertFunction(c.Argument(0))
			if !ok {
				return nil, errors.New("waitForResponse expects a predicate function")
			}
			timeout := 10 * time.Second
			if t := c.Argument(1); !goja.IsUndefined(t) {
				timeout = time.Duration(t.ToInteger()) * time.Millisecond
			}
			return p.WaitForResponse(ctx, func(e NetworkLogEntry) bool {
				r, err := pred(goja.Undefined(), h.FromJSON(e))
				return err == nil && r.ToBoolean()
			}, timeout)
		}),
		"locator": func(c goja.FunctionCall) goja.Value {
			l := p.Locator(argString(c, 0))
			return h.object(map[string]func(goja.FunctionCall) goja.Value{
				"click": h.Async(func(goja.FunctionCall) (any, error) { return nil, l.Click(ctx) }),
				"fill": h.Async(func(c goja.FunctionCall) (any, error) {
					return nil, l.Fill(ctx, argString(c, 0))
				}),
				"textContent": h.Async(func(goja.FunctionCall) (any, error) {
					s, err := l.TextContent(ctx)
					if err != nil {
						return nil, err
					}
					if s == nil {
						return goja.Null(), nil
					}
					return *s, nil
				}),
			})
		},
		"getByRole": func(c goja.FunctionCall) goja.Value {
			name := ""
			if o, ok := c.Argument(1).(*goja.Object); ok {
				if n := o.Get("name"); n != nil && !goja.IsUndefined(n) {
					name = n.String()
				}
			}
			return h.refMatcher(p.GetByRole(argString(c, 0), name))
		},
		"getByText": func(c goja.FunctionCall) goja.Value {
			return h.refMatcher(p.GetByText(argString(c, 0)))
		},
	})
}

// ReplParams are the inputs of RunRepl.
type ReplParams struct {
	Code     string
	Page     *Page
	Bindings map[string]Binding
}

// RunRepl evaluates a Playwright-syntax snippet inside an async function with
// `page`, `console` and any extra bindings, then formats the output (signals
// footer + >4 KB offload). Execution is interrupted after ReplTimeout.
func RunRepl(ctx context.Context, p ReplParams) (Output, error) {
	ctx, cancel := context.WithTimeout(ctx, ReplTimeout)
	defer cancel()

	vm := goja.New()
	h := &JSHelper{vm: vm, ctx: ctx}
	stop := context.AfterFunc(ctx, func() { vm.Interrupt("Script execution timed out after 15000ms") })
	defer stop()

	var logs []string
	joinArgs := func(c goja.FunctionCall) string {
		parts := make([]string, len(c.Arguments))
		for i, a := range c.Arguments {
			parts[i] = a.String()
		}
		return strings.Join(parts, " ")
	}
	console := vm.NewObject()
	_ = console.Set("log", func(c goja.FunctionCall) goja.Value { logs = append(logs, joinArgs(c)); return goja.Undefined() })
	_ = console.Set("error", func(c goja.FunctionCall) goja.Value {
		logs = append(logs, "[err] "+joinArgs(c))
		return goja.Undefined()
	})
	_ = vm.Set("console", console)
	_ = vm.Set("page", h.pageObject(p.Page))
	for name, b := range p.Bindings {
		_ = vm.Set(name, b(vm, h))
	}

	v, err := vm.RunString("(async () => {\n" + p.Code + "\n})()")
	if err != nil {
		return Output{}, jsError(err)
	}
	promise, ok := v.Export().(*goja.Promise)
	if !ok {
		return Output{}, errors.New("repl did not return a promise")
	}
	switch promise.State() {
	case goja.PromiseStateRejected:
		r := promise.Result()
		if o, ok := r.(*goja.Object); ok {
			if m := o.Get("message"); m != nil {
				return Output{}, errors.New(m.String())
			}
		}
		return Output{}, errors.New(r.String())
	case goja.PromiseStatePending:
		return Output{}, errors.New("repl promise did not settle (unsupported async primitive)")
	}

	parts := append([]string(nil), logs...)
	if res := promise.Result(); res != nil && !goja.IsUndefined(res) {
		if s, ok := res.Export().(string); ok {
			parts = append(parts, s)
		} else {
			parts = append(parts, stringify(vm, res))
		}
	}
	out := strings.Join(parts, "\n")
	if out == "" {
		out = "OK"
	}
	return p.Page.FormatOutput(out)
}

func stringify(vm *goja.Runtime, v goja.Value) string {
	jsonObj := vm.Get("JSON").ToObject(vm)
	fn, ok := goja.AssertFunction(jsonObj.Get("stringify"))
	if !ok {
		return v.String()
	}
	r, err := fn(jsonObj, v, goja.Null(), vm.ToValue(2))
	if err != nil || goja.IsUndefined(r) {
		return "undefined"
	}
	return r.String()
}

func jsError(err error) error {
	var ex *goja.Exception
	if errors.As(err, &ex) {
		return errors.New(ex.Value().String())
	}
	var intr *goja.InterruptedError
	if errors.As(err, &intr) {
		return fmt.Errorf("%v", intr.Value())
	}
	return err
}

// MinimalBrowserMCPTool describes one tool of the 4-tool Browser MCP surface
// for sandboxed clients that cannot use repl + bash.
type MinimalBrowserMCPTool struct {
	Name        string `json:"name"`
	Description string `json:"description"`
}

// MinimalBrowserMCPTools is the fixed 4-tool surface.
var MinimalBrowserMCPTools = []MinimalBrowserMCPTool{
	{"browser_snapshot", "Capture a compact accessibility + DOM snapshot with virtual refs."},
	{"browser_act", "Execute click, fill, select, or goto using virtual refs."},
	{"browser_eval", "Evaluate a short JS expression in the active page."},
	{"browser_status", "Return recent console errors, network requests, and signals."},
}

// Harness is the lean `repl` + `bash` agent surface.
type Harness struct {
	Page     *Page
	Bindings map[string]Binding
}

// Repl runs a REPL snippet.
func (h *Harness) Repl(ctx context.Context, code string) (Output, error) {
	return RunRepl(ctx, ReplParams{Code: code, Page: h.Page, Bindings: h.Bindings})
}

const (
	bashTimeout   = 30 * time.Second
	bashMaxBuffer = 1024 * 1024
)

type cappedBuffer struct {
	buf      bytes.Buffer
	overflow bool
}

func (c *cappedBuffer) Write(b []byte) (int, error) {
	if c.buf.Len()+len(b) > bashMaxBuffer {
		c.overflow = true
		return 0, errors.New("maxBuffer exceeded")
	}
	return c.buf.Write(b)
}

// Bash runs command via /bin/zsh -c in cwd (30 s timeout, 1 MiB per stream).
// A non-zero exit is returned as an error, like Node's execFile.
func (h *Harness) Bash(ctx context.Context, command, cwd string) (Output, error) {
	ctx, cancel := context.WithTimeout(ctx, bashTimeout)
	defer cancel()
	cmd := exec.CommandContext(ctx, "/bin/zsh", "-c", command)
	cmd.Dir = cwd
	var stdout, stderr cappedBuffer
	cmd.Stdout, cmd.Stderr = &stdout, &stderr
	if err := cmd.Run(); err != nil {
		if stdout.overflow || stderr.overflow {
			return Output{}, errors.New("stdout maxBuffer length exceeded")
		}
		return Output{}, fmt.Errorf("Command failed: /bin/zsh -c %s: %w\n%s", command, err, stderr.buf.String())
	}
	var parts []string
	for _, s := range []string{stdout.buf.String(), stderr.buf.String()} {
		if s != "" {
			parts = append(parts, s)
		}
	}
	combined := strings.Join(parts, "\n")
	if combined == "" {
		combined = "(no output)"
	}
	return h.Page.FormatOutput(combined)
}
