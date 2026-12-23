package cdp

import (
	"context"
	"encoding/json"
	"net"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"testing"
	"time"

	"github.com/coder/websocket"
)

type frame struct {
	ID        int64          `json:"id"`
	Method    string         `json:"method"`
	Params    map[string]any `json:"params"`
	SessionID string         `json:"sessionId"`
}

// fakeBrowser answers CDP frames; behaviour is keyed by method.
type fakeBrowser struct {
	mu       sync.Mutex
	frames   []frame
	authSeen string
}

func (b *fakeBrowser) handler(t *testing.T) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		b.mu.Lock()
		b.authSeen = r.Header.Get("Authorization")
		b.mu.Unlock()
		c, err := websocket.Accept(w, r, nil)
		if err != nil {
			return
		}
		defer c.CloseNow()
		ctx := r.Context()
		send := func(v any) { b, _ := json.Marshal(v); _ = c.Write(ctx, websocket.MessageText, b) }
		for {
			_, data, err := c.Read(ctx)
			if err != nil {
				return
			}
			var f frame
			_ = json.Unmarshal(data, &f)
			b.mu.Lock()
			b.frames = append(b.frames, f)
			b.mu.Unlock()
			switch f.Method {
			case "Target.setAutoAttach":
				send(map[string]any{"method": "Target.attachedToTarget", "params": map[string]any{
					"sessionId": "S-iframe", "targetInfo": map[string]any{"targetId": "T1", "type": "iframe", "url": "https://pay.test"},
				}})
				send(map[string]any{"method": "Target.attachedToTarget", "params": map[string]any{
					"sessionId": "S-worker", "targetInfo": map[string]any{"targetId": "T2", "type": "worker", "url": "w"},
				}})
				send(map[string]any{"id": f.ID, "result": map[string]any{}})
			case "Runtime.evaluate":
				send(map[string]any{"id": f.ID, "sessionId": f.SessionID, "result": map[string]any{"result": map[string]any{"value": f.SessionID}}})
			case "Bad.method":
				send(map[string]any{"id": f.ID, "error": map[string]any{"code": -32601, "message": "'Bad.method' wasn't found"}})
			case "Hang.forever":
				// never answer
			case "Hang.detach":
				send(map[string]any{"method": "Target.detachedFromTarget", "params": map[string]any{"sessionId": f.SessionID}})
			default:
				send(map[string]any{"id": f.ID})
			}
		}
	}
}

func TestClientMultiplexesFlattenedSessions(t *testing.T) {
	b := &fakeBrowser{}
	ts := httptest.NewServer(b.handler(t))
	defer ts.Close()

	ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()
	c := NewClient(300 * time.Millisecond)
	if err := c.Connect(ctx, ConnectOptions{WSURL: "ws" + strings.TrimPrefix(ts.URL, "http")}); err != nil {
		t.Fatal(err)
	}
	defer c.Close()

	b.mu.Lock()
	first := b.frames[0]
	b.mu.Unlock()
	if first.Method != "Target.setAutoAttach" || first.Params["flatten"] != true || first.Params["autoAttach"] != true {
		t.Fatalf("first frame %+v", first)
	}
	kids := c.ChildSessions()
	if len(kids) != 1 || kids[0].SessionID != "S-iframe" || kids[0].URL != "https://pay.test" {
		t.Fatalf("children %+v", kids)
	}

	// Concurrent calls on different sessions resolve to the right callers.
	var wg sync.WaitGroup
	for _, s := range []string{"", "S-iframe", "S-worker"} {
		wg.Add(1)
		go func() {
			defer wg.Done()
			raw, err := c.Send(ctx, "Runtime.evaluate", nil, s)
			if err != nil {
				t.Error(err)
				return
			}
			var r struct{ Result struct{ Value string } }
			_ = json.Unmarshal(raw, &r)
			if r.Result.Value != s {
				t.Errorf("session %q got %q", s, r.Result.Value)
			}
		}()
	}
	wg.Wait()

	if raw, err := c.Send(ctx, "Page.enable", nil, ""); err != nil || string(raw) != "{}" {
		t.Fatalf("empty result should be {}: %s %v", raw, err)
	}
	if _, err := c.Send(ctx, "Bad.method", nil, ""); err == nil || err.Error() != "CDP -32601: 'Bad.method' wasn't found" {
		t.Fatalf("protocol error %v", err)
	}
	if _, err := c.Send(ctx, "Hang.forever", nil, ""); err == nil || err.Error() != "CDP timeout after 300ms: Hang.forever" {
		t.Fatalf("timeout error %v", err)
	}
	if _, err := c.Send(ctx, "Hang.detach", nil, "S-iframe"); err == nil || err.Error() != "Target detached or navigated" {
		t.Fatalf("detach error %v", err)
	}
	if len(c.ChildSessions()) != 0 {
		t.Fatal("detached session should be forgotten")
	}

	got := make(chan string, 1)
	off := c.On("Custom.event", func(_ json.RawMessage, sid string) { got <- sid })
	off()
	c.On("Custom.event", func(_ json.RawMessage, sid string) { got <- "second:" + sid })
	c.emit("Custom.event", json.RawMessage(`{}`), "S1")
	if v := <-got; v != "second:S1" {
		t.Fatalf("handler dispatch %q", v)
	}

	_ = c.Close()
	if _, err := c.Send(ctx, "Page.enable", nil, ""); err != ErrNotConnected {
		t.Fatalf("after close: %v", err)
	}
}

func TestClientConnectsOverRippleLocalBridgeSocket(t *testing.T) {
	dir, err := os.MkdirTemp("", "rb") // short path: unix sockets cap at ~104 bytes on macOS
	if err != nil {
		t.Fatal(err)
	}
	defer os.RemoveAll(dir)
	sock := filepath.Join(dir, "bridge.sock")
	tok := filepath.Join(dir, "bridge.token")
	_ = os.WriteFile(tok, []byte("s3cret\n"), 0o600)

	ln, err := net.Listen("unix", sock)
	if err != nil {
		t.Fatal(err)
	}
	b := &fakeBrowser{}
	srv := &http.Server{Handler: b.handler(t)}
	go func() { _ = srv.Serve(ln) }()
	defer srv.Close()

	ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()
	c := NewClient(0)
	if err := c.Connect(ctx, ConnectOptions{SocketPath: sock, TokenPath: tok}); err != nil {
		t.Fatal(err)
	}
	defer c.Close()
	b.mu.Lock()
	defer b.mu.Unlock()
	if b.authSeen != "Bearer s3cret" {
		t.Fatalf("bridge auth header %q", b.authSeen)
	}
}
