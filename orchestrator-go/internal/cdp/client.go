// Package cdp is a multiplexed Chrome DevTools Protocol client. It speaks to
// either the RippleLocalBridge Unix socket (~/.ripple/bridge.sock with the
// bearer token in ~/.ripple/bridge.token) or a standard ws:// endpoint, and
// tracks flattened OOPIF child sessions via Target.setAutoAttach{flatten:true}.
package cdp

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"net"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"

	"github.com/coder/websocket"
)

// Handler receives an event's params and the flattened sessionId ("" for the
// browser/root session). Handlers run on the reader goroutine and must not
// block; spawn a goroutine for any follow-up Send.
type Handler func(params json.RawMessage, sessionID string)

// ChildSession is an attached OOPIF iframe target.
type ChildSession struct {
	SessionID string `json:"sessionId"`
	Type      string `json:"type"`
	URL       string `json:"url"`
}

// Transport is what Ripplewright needs from a CDP connection; tests supply mocks.
type Transport interface {
	// Send issues method on sessionID ("" = root) and returns the raw result.
	Send(ctx context.Context, method string, params any, sessionID string) (json.RawMessage, error)
	// On subscribes to an event; the returned func unsubscribes.
	On(method string, h Handler) (off func())
	// ChildSessions lists attached iframe sessions in attach order.
	ChildSessions() []ChildSession
	Close() error
}

// Error is a protocol-level error response.
type Error struct {
	Code    int    `json:"code"`
	Message string `json:"message"`
}

func (e *Error) Error() string { return fmt.Sprintf("CDP %d: %s", e.Code, e.Message) }

// ErrNotConnected is returned by Send before Connect or after Close.
var ErrNotConnected = errors.New("CDP socket is not connected")

type result struct {
	raw json.RawMessage
	err error
}

type pendingCall struct {
	ch        chan result
	sessionID string
}

type sessionInfo struct {
	targetID, typ, url string
}

type handlerEntry struct {
	id int
	h  Handler
}

// Client implements Transport over a WebSocket.
type Client struct {
	defaultTimeout time.Duration

	mu        sync.Mutex
	conn      *websocket.Conn
	nextID    int64
	pending   map[int64]*pendingCall
	sessions  map[string]sessionInfo
	sessOrder []string
	handlers  map[string][]handlerEntry
	nextHID   int
	done      chan struct{}
}

// NewClient returns an unconnected client; timeout<=0 defaults to 10s.
func NewClient(defaultTimeout time.Duration) *Client {
	if defaultTimeout <= 0 {
		defaultTimeout = 10 * time.Second
	}
	return &Client{
		defaultTimeout: defaultTimeout,
		pending:        map[int64]*pendingCall{},
		sessions:       map[string]sessionInfo{},
		handlers:       map[string][]handlerEntry{},
	}
}

// ConnectOptions selects the endpoint. With WSURL empty, the RippleLocalBridge
// Unix socket is used (defaults under ~/.ripple).
type ConnectOptions struct {
	WSURL      string
	SocketPath string
	TokenPath  string
}

// Connect dials, starts the reader and enables flattened auto-attach.
func (c *Client) Connect(ctx context.Context, opts ConnectOptions) error {
	var (
		conn *websocket.Conn
		err  error
	)
	if opts.WSURL != "" {
		conn, _, err = websocket.Dial(ctx, opts.WSURL, nil)
	} else {
		home, herr := os.UserHomeDir()
		if herr != nil {
			return herr
		}
		dir := filepath.Join(home, ".ripple")
		sock := opts.SocketPath
		if sock == "" {
			sock = filepath.Join(dir, "bridge.sock")
		}
		tokPath := opts.TokenPath
		if tokPath == "" {
			tokPath = filepath.Join(dir, "bridge.token")
		}
		raw, rerr := os.ReadFile(tokPath)
		if rerr != nil {
			return fmt.Errorf("read bridge token: %w", rerr)
		}
		token := strings.TrimSpace(string(raw))
		hc := &http.Client{Transport: &http.Transport{
			DialContext: func(ctx context.Context, _, _ string) (net.Conn, error) {
				var d net.Dialer
				return d.DialContext(ctx, "unix", sock)
			},
		}}
		conn, _, err = websocket.Dial(ctx, "ws://localhost/devtools/browser", &websocket.DialOptions{
			HTTPClient: hc,
			HTTPHeader: http.Header{"Authorization": {"Bearer " + token}},
		})
	}
	if err != nil {
		return fmt.Errorf("cdp dial: %w", err)
	}
	return c.attach(ctx, conn)
}

// attach wires an established connection (also used by tests).
func (c *Client) attach(ctx context.Context, conn *websocket.Conn) error {
	conn.SetReadLimit(512 << 20) // screenshots / DOM snapshots can be large
	c.mu.Lock()
	c.conn = conn
	c.done = make(chan struct{})
	c.mu.Unlock()

	c.On("Target.attachedToTarget", func(p json.RawMessage, _ string) {
		var v struct {
			SessionID  string `json:"sessionId"`
			TargetInfo struct {
				TargetID string `json:"targetId"`
				Type     string `json:"type"`
				URL      string `json:"url"`
			} `json:"targetInfo"`
		}
		if json.Unmarshal(p, &v) != nil {
			return
		}
		c.mu.Lock()
		if _, ok := c.sessions[v.SessionID]; !ok {
			c.sessOrder = append(c.sessOrder, v.SessionID)
		}
		c.sessions[v.SessionID] = sessionInfo{v.TargetInfo.TargetID, v.TargetInfo.Type, v.TargetInfo.URL}
		c.mu.Unlock()
	})
	c.On("Target.detachedFromTarget", func(p json.RawMessage, _ string) {
		var v struct {
			SessionID string `json:"sessionId"`
		}
		if json.Unmarshal(p, &v) != nil {
			return
		}
		c.mu.Lock()
		delete(c.sessions, v.SessionID)
		for i, id := range c.sessOrder {
			if id == v.SessionID {
				c.sessOrder = append(c.sessOrder[:i], c.sessOrder[i+1:]...)
				break
			}
		}
		c.mu.Unlock()
		c.abortSession(v.SessionID, false, "Target detached or navigated")
	})
	c.On("Inspector.targetCrashed", func(_ json.RawMessage, sessionID string) {
		c.abortSession(sessionID, sessionID == "", "Target crashed")
	})

	go c.readLoop(conn)

	_, err := c.Send(ctx, "Target.setAutoAttach", map[string]any{
		"autoAttach": true, "waitForDebuggerOnStart": false, "flatten": true,
	}, "")
	return err
}

func (c *Client) readLoop(conn *websocket.Conn) {
	defer func() {
		c.abortSession("", true, "CDP connection closed")
		c.mu.Lock()
		if c.conn == conn {
			c.conn = nil
		}
		if c.done != nil {
			close(c.done)
			c.done = nil
		}
		c.mu.Unlock()
	}()
	for {
		_, data, err := conn.Read(context.Background())
		if err != nil {
			return
		}
		var msg struct {
			ID        *int64          `json:"id"`
			Method    string          `json:"method"`
			Params    json.RawMessage `json:"params"`
			SessionID string          `json:"sessionId"`
			Result    json.RawMessage `json:"result"`
			Error     *Error          `json:"error"`
		}
		if json.Unmarshal(data, &msg) != nil {
			continue
		}
		if msg.ID != nil {
			c.mu.Lock()
			call, ok := c.pending[*msg.ID]
			delete(c.pending, *msg.ID)
			c.mu.Unlock()
			if !ok {
				continue
			}
			if msg.Error != nil {
				call.ch <- result{err: msg.Error}
			} else {
				res := msg.Result
				if len(res) == 0 || string(res) == "null" {
					res = json.RawMessage("{}")
				}
				call.ch <- result{raw: res}
			}
			continue
		}
		if msg.Method != "" {
			params := msg.Params
			if len(params) == 0 {
				params = json.RawMessage("{}")
			}
			c.emit(msg.Method, params, msg.SessionID)
		}
	}
}

func (c *Client) emit(method string, params json.RawMessage, sessionID string) {
	c.mu.Lock()
	hs := append([]handlerEntry(nil), c.handlers[method]...)
	c.mu.Unlock()
	for _, e := range hs {
		e.h(params, sessionID)
	}
}

// abortSession fails pending calls for sessionID, or all of them when all is set.
func (c *Client) abortSession(sessionID string, all bool, reason string) {
	c.mu.Lock()
	var victims []*pendingCall
	for id, call := range c.pending {
		if all || call.sessionID == sessionID {
			victims = append(victims, call)
			delete(c.pending, id)
		}
	}
	c.mu.Unlock()
	for _, v := range victims {
		v.ch <- result{err: errors.New(reason)}
	}
}

// On implements Transport.
func (c *Client) On(method string, h Handler) func() {
	c.mu.Lock()
	c.nextHID++
	id := c.nextHID
	c.handlers[method] = append(c.handlers[method], handlerEntry{id: id, h: h})
	c.mu.Unlock()
	return func() {
		c.mu.Lock()
		defer c.mu.Unlock()
		list := c.handlers[method]
		for i, e := range list {
			if e.id == id {
				c.handlers[method] = append(list[:i:i], list[i+1:]...)
				return
			}
		}
	}
}

// ChildSessions implements Transport (iframe targets only).
func (c *Client) ChildSessions() []ChildSession {
	c.mu.Lock()
	defer c.mu.Unlock()
	var out []ChildSession
	for _, id := range c.sessOrder {
		if info := c.sessions[id]; info.typ == "iframe" {
			out = append(out, ChildSession{SessionID: id, Type: info.typ, URL: info.url})
		}
	}
	return out
}

// Send implements Transport. The default timeout applies unless ctx has an
// earlier deadline.
func (c *Client) Send(ctx context.Context, method string, params any, sessionID string) (json.RawMessage, error) {
	if params == nil {
		params = map[string]any{}
	}
	c.mu.Lock()
	conn := c.conn
	if conn == nil {
		c.mu.Unlock()
		return nil, ErrNotConnected
	}
	c.nextID++
	id := c.nextID
	call := &pendingCall{ch: make(chan result, 1), sessionID: sessionID}
	c.pending[id] = call
	c.mu.Unlock()

	frame := map[string]any{"id": id, "method": method, "params": params}
	if sessionID != "" {
		frame["sessionId"] = sessionID
	}
	data, err := json.Marshal(frame)
	if err != nil {
		c.forget(id)
		return nil, err
	}

	tctx, cancel := context.WithTimeout(ctx, c.defaultTimeout)
	defer cancel()
	if err := conn.Write(tctx, websocket.MessageText, data); err != nil {
		c.forget(id)
		return nil, fmt.Errorf("cdp write %s: %w", method, err)
	}
	select {
	case r := <-call.ch:
		return r.raw, r.err
	case <-tctx.Done():
		c.forget(id)
		if ctx.Err() != nil {
			return nil, ctx.Err()
		}
		return nil, fmt.Errorf("CDP timeout after %dms: %s", c.defaultTimeout.Milliseconds(), method)
	}
}

func (c *Client) forget(id int64) {
	c.mu.Lock()
	delete(c.pending, id)
	c.mu.Unlock()
}

// Close aborts pending calls and closes the socket.
func (c *Client) Close() error {
	c.abortSession("", true, "CDP client closed")
	c.mu.Lock()
	conn := c.conn
	c.conn = nil
	c.mu.Unlock()
	if conn == nil {
		return nil
	}
	return conn.Close(websocket.StatusNormalClosure, "")
}
