// Package cdptest provides an in-memory cdp.Transport for tests.
package cdptest

import (
	"context"
	"encoding/json"
	"sync"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/cdp"
)

// Call records one Send.
type Call struct {
	Method    string
	Params    map[string]any
	SessionID string
}

// Responder returns the result for a call; nil means {}.
type Responder func(c Call) any

// Mock is a scriptable Transport.
type Mock struct {
	Respond  Responder
	Children []cdp.ChildSession

	mu       sync.Mutex
	calls    []Call
	handlers map[string][]cdp.Handler
}

// New returns a Mock using respond.
func New(respond Responder) *Mock {
	return &Mock{Respond: respond, handlers: map[string][]cdp.Handler{}}
}

// Send implements cdp.Transport.
func (m *Mock) Send(_ context.Context, method string, params any, sessionID string) (json.RawMessage, error) {
	var p map[string]any
	if params != nil {
		b, _ := json.Marshal(params)
		_ = json.Unmarshal(b, &p)
	}
	c := Call{Method: method, Params: p, SessionID: sessionID}
	m.mu.Lock()
	m.calls = append(m.calls, c)
	m.mu.Unlock()
	var res any
	if m.Respond != nil {
		res = m.Respond(c)
	}
	if res == nil {
		return json.RawMessage("{}"), nil
	}
	if err, ok := res.(error); ok {
		return nil, err
	}
	return json.Marshal(res)
}

// On implements cdp.Transport.
func (m *Mock) On(method string, h cdp.Handler) func() {
	m.mu.Lock()
	m.handlers[method] = append(m.handlers[method], h)
	m.mu.Unlock()
	return func() {}
}

// Emit fires an event to subscribers.
func (m *Mock) Emit(method string, params any, sessionID string) {
	b, _ := json.Marshal(params)
	m.mu.Lock()
	hs := append([]cdp.Handler(nil), m.handlers[method]...)
	m.mu.Unlock()
	for _, h := range hs {
		h(b, sessionID)
	}
}

// ChildSessions implements cdp.Transport.
func (m *Mock) ChildSessions() []cdp.ChildSession { return m.Children }

// Close implements cdp.Transport.
func (m *Mock) Close() error { return nil }

// Calls returns recorded calls.
func (m *Mock) Calls() []Call {
	m.mu.Lock()
	defer m.mu.Unlock()
	return append([]Call(nil), m.calls...)
}

// Filter returns calls with the given method.
func (m *Mock) Filter(method string) []Call {
	var out []Call
	for _, c := range m.Calls() {
		if c.Method == method {
			out = append(out, c)
		}
	}
	return out
}

// AXNode is a compact helper to build Accessibility nodes.
func AXNode(id, role, name string, backendID int, children ...string) map[string]any {
	n := map[string]any{"nodeId": id, "role": map[string]any{"type": "role", "value": role}}
	if name != "" {
		n["name"] = map[string]any{"type": "computedString", "value": name}
	}
	if backendID != 0 {
		n["backendDOMNodeId"] = backendID
	}
	if len(children) > 0 {
		n["childIds"] = children
	}
	return n
}
