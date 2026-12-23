package ripplewright

import (
	"context"
	"errors"
	"os"
	"reflect"
	"strings"
	"testing"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/cdp"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/cdp/cdptest"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
)

func ip(i int) *int { return &i }

// loginMock mirrors MockCdpTransport in ripplewright.test.ts.
func loginMock() *cdptest.Mock {
	return cdptest.New(func(c cdptest.Call) any {
		switch c.Method {
		case "Accessibility.getFullAXTree":
			pw := cdptest.AXNode("3", "textbox", "Password", 103)
			pw["value"] = map[string]any{"type": "string", "value": "SuperSecret123!"}
			return map[string]any{"nodes": []any{
				cdptest.AXNode("1", "RootWebArea", "", 0, "2", "3", "4"),
				cdptest.AXNode("2", "generic", "Clickable Card", 102),
				pw,
				cdptest.AXNode("4", "button", "Submit", 104),
			}}
		case "DOMSnapshot.captureSnapshot":
			return map[string]any{
				"strings": []string{"DIV", "INPUT", "type", "password", "BUTTON"},
				"documents": []any{map[string]any{
					"nodes": map[string]any{
						"backendNodeId": []int{102, 103, 104},
						"nodeName":      []int{0, 1, 4},
						"attributes":    [][]int{{}, {2, 3}, {}},
						"isClickable":   map[string]any{"index": []int{0, 2}},
					},
					"layout": map[string]any{
						"nodeIndex": []int{0, 1, 2},
						"bounds":    [][]float64{{10, 10, 100, 30}, {10, 50, 200, 30}, {10, 90, 80, 30}},
					},
				}},
			}
		case "Runtime.evaluate":
			return map[string]any{"result": map[string]any{"value": map[string]any{
				"url": "http://127.0.0.1:4100/login", "title": "Login",
				"webMcpTools": []any{map[string]any{"name": "searchDocs"}},
			}}}
		}
		return nil
	})
}

func TestSnapshotElevatesClickableDivsAndRedactsPasswords(t *testing.T) {
	pw := RawAXNode{NodeID: "3", Role: &AXValue{"role", "textbox"}, Name: &AXValue{"computedString", "Password"},
		Value: &AXValue{"string", "hunter2"}, BackendDOMNodeID: ip(11)}
	snap := BuildSnapshot(BuildParams{
		Generation: 1, URL: "https://example.test/login", Title: "Test Login",
		Frames: []FrameInput{{
			FrameID: "f0",
			Nodes: []RawAXNode{
				{NodeID: "1", Role: &AXValue{"role", "RootWebArea"}, ChildIDs: []string{"2", "3"}},
				{NodeID: "2", Role: &AXValue{"role", "generic"}, Name: &AXValue{"computedString", "Clickable Div"}, BackendDOMNodeID: ip(10)},
				pw,
			},
			DOMMeta: map[int]DOMMeta{
				10: {BackendDOMNodeID: 10, TagName: "DIV", Clickable: true},
				11: {BackendDOMNodeID: 11, TagName: "INPUT", InputType: "password"},
			},
		}},
		WebMCPTools: []WebMCPTool{{Name: "searchDocs"}},
	})
	for _, want := range []string{"[WebMCP tools]: searchDocs", `[f0:e1] button "Clickable Div"`, `value="••••••"`} {
		if !strings.Contains(snap.Text, want) {
			t.Errorf("snapshot missing %q:\n%s", want, snap.Text)
		}
	}
	if strings.Contains(snap.Text, "hunter2") {
		t.Fatal("snapshot leaked password")
	}
}

func TestSnapshotTextIsByteCompatible(t *testing.T) {
	p := NewPage(Options{CDP: loginMock(), ArtifactDir: t.TempDir(), DownloadDir: t.TempDir()})
	snap, err := p.Snapshot(context.Background())
	if err != nil {
		t.Fatal(err)
	}
	want := strings.Join([]string{
		"[Snapshot gen=1] Login — http://127.0.0.1:4100/login",
		"[WebMCP tools]: searchDocs",
		`RootWebArea`,
		`  [f0:e1] button "Clickable Card"`,
		`  [f0:e2] textbox "Password" value="••••••" {type=password}`,
		`  [f0:e3] button "Submit"`,
	}, "\n")
	// RootWebArea has no name and is not interactive/heading → not emitted.
	want = strings.Replace(want, "RootWebArea\n  ", "", 1)
	want = strings.ReplaceAll(want, "\n  [", "\n[")
	if snap.Text != want {
		t.Fatalf("snapshot text mismatch\n got:\n%s\nwant:\n%s", snap.Text, want)
	}
}

func TestStaleRefsAndTrustedClicks(t *testing.T) {
	ctx := context.Background()
	m := loginMock()
	p := NewPage(Options{CDP: m, ArtifactDir: t.TempDir(), DownloadDir: t.TempDir()})
	snap, err := p.Snapshot(ctx)
	if err != nil {
		t.Fatal(err)
	}
	if _, ok := snap.Ref("f0:e1"); !ok {
		t.Fatal("missing f0:e1")
	}
	if err := p.ClickRef(ctx, "f0:e1"); err != nil {
		t.Fatal(err)
	}
	var kinds []any
	for _, c := range m.Filter("Input.dispatchMouseEvent") {
		kinds = append(kinds, c.Params["type"])
	}
	if !reflect.DeepEqual(kinds, []any{"mouseMoved", "mousePressed", "mouseReleased"}) {
		t.Fatalf("mouse events = %v", kinds)
	}
	if c := m.Filter("Input.dispatchMouseEvent")[0]; c.Params["x"] != 60.0 || c.Params["y"] != 25.0 {
		t.Fatalf("click center = %v,%v", c.Params["x"], c.Params["y"])
	}

	if err := p.Goto(ctx, "http://127.0.0.1:4100/next"); err != nil {
		t.Fatal(err)
	}
	err = p.ClickRef(ctx, "f0:e1")
	var stale *RefStaleError
	if !errors.As(err, &stale) || stale.Code() != "browser_ref_stale" {
		t.Fatalf("expected RefStaleError, got %v", err)
	}
}

func TestRedactHeadersAndOffloadLargeOutputs(t *testing.T) {
	r := RedactHeaders(map[string]any{
		"Authorization": "Bearer secret-token", "Cookie": "session=abc", "Content-Type": "application/json",
	})
	if r["Authorization"] != "[REDACTED]" || r["Cookie"] != "[REDACTED]" || r["Content-Type"] != "application/json" {
		t.Fatalf("redacted = %v", r)
	}

	dir := t.TempDir()
	p := NewPage(Options{CDP: loginMock(), ArtifactDir: dir})
	p.PushSignal(types.SignalConsoleError, "TypeError: boom", "")
	res, err := RunRepl(context.Background(), ReplParams{Code: `return 'a'.repeat(5000);`, Page: p})
	if err != nil {
		t.Fatal(err)
	}
	if res.ArtifactPath == "" {
		t.Fatal("expected artifact path")
	}
	if !strings.Contains(res.Output, "[signals] console_error: TypeError: boom") {
		t.Fatalf("output = %q", res.Output)
	}
	if !strings.Contains(res.Output, "[truncated; full 5000 bytes saved to ") {
		t.Fatalf("output = %q", res.Output)
	}
	st, err := os.Stat(res.ArtifactPath)
	if err != nil || st.Size() != 5000 || st.Mode().Perm() != 0o600 {
		t.Fatalf("artifact stat %v %v", st, err)
	}
}

func TestReplAwaitsPageAPIAndLogs(t *testing.T) {
	ctx := context.Background()
	m := loginMock()
	p := NewPage(Options{CDP: m, ArtifactDir: t.TempDir(), DownloadDir: t.TempDir()})
	res, err := RunRepl(ctx, ReplParams{Page: p, Code: `
		const snap = await page.snapshot();
		console.log('gen', snap.generation);
		await page.getByRole('button', { name: 'Submit' }).click();
		return { refs: Object.keys(snap.refs).length, ref: page.getByText('Card').ref() };
	`})
	if err != nil {
		t.Fatal(err)
	}
	want := "gen 1\n{\n  \"refs\": 3,\n  \"ref\": \"f0:e1\"\n}"
	if res.Output != want {
		t.Fatalf("output = %q, want %q", res.Output, want)
	}
	if n := len(m.Filter("Input.dispatchMouseEvent")); n != 3 {
		t.Fatalf("expected one click (3 mouse events), got %d", n)
	}

	_, err = RunRepl(ctx, ReplParams{Page: p, Code: `await page.goto('x'); await page.clickRef('f0:e1');`})
	if err == nil || !strings.Contains(err.Error(), "browser_ref_stale") {
		t.Fatalf("expected stale error, got %v", err)
	}
	_, err = RunRepl(ctx, ReplParams{Page: p, Code: `throw new Error('kaboom')`})
	if err == nil || err.Error() != "kaboom" {
		t.Fatalf("expected kaboom, got %v", err)
	}
}

func TestReplTimesOut(t *testing.T) {
	if testing.Short() {
		t.Skip("slow")
	}
	ctx, cancel := context.WithTimeout(context.Background(), 200*time.Millisecond)
	defer cancel()
	p := NewPage(Options{CDP: loginMock(), ArtifactDir: t.TempDir()})
	_, err := RunRepl(ctx, ReplParams{Page: p, Code: `for(;;){}`})
	if err == nil || !strings.Contains(err.Error(), "timed out") {
		t.Fatalf("expected timeout, got %v", err)
	}
}

// Port of "routes OOPIF iframe refs to child sessionId and detects MFA inputs".
func TestOOPIFRoutingAndMFADetection(t *testing.T) {
	ctx := context.Background()
	m := cdptest.New(func(c cdptest.Call) any {
		child := c.SessionID == "child-iframe-1"
		switch c.Method {
		case "Accessibility.getFullAXTree":
			if child {
				return map[string]any{"nodes": []any{
					cdptest.AXNode("c1", "RootWebArea", "", 0, "c2"),
					cdptest.AXNode("c2", "button", "Pay in Iframe", 501),
				}}
			}
			return map[string]any{"nodes": []any{
				cdptest.AXNode("m1", "RootWebArea", "", 0, "m2"),
				cdptest.AXNode("m2", "textbox", "2FA Code", 101),
			}}
		case "DOMSnapshot.captureSnapshot":
			if child {
				return map[string]any{"strings": []string{"BUTTON"}, "documents": []any{map[string]any{
					"nodes":  map[string]any{"backendNodeId": []int{501}, "nodeName": []int{0}, "attributes": [][]int{{}}, "isClickable": map[string]any{"index": []int{0}}},
					"layout": map[string]any{"nodeIndex": []int{0}, "bounds": [][]float64{{20, 20, 90, 30}}},
				}}}
			}
			return map[string]any{"strings": []string{"INPUT", "autocomplete", "one-time-code"}, "documents": []any{map[string]any{
				"nodes":  map[string]any{"backendNodeId": []int{101}, "nodeName": []int{0}, "attributes": [][]int{{1, 2}}, "isClickable": map[string]any{"index": []int{}}},
				"layout": map[string]any{"nodeIndex": []int{0}, "bounds": [][]float64{{10, 10, 120, 30}}},
			}}}
		case "Runtime.evaluate":
			return map[string]any{"result": map[string]any{"value": map[string]any{
				"url": "https://app.example.com/checkout", "title": "Checkout", "webMcpTools": []any{},
			}}}
		}
		return nil
	})
	m.Children = []cdp.ChildSession{{SessionID: "child-iframe-1", Type: "iframe", URL: "https://payments.example.com/frame"}}

	p := NewPage(Options{CDP: m, ArtifactDir: t.TempDir(), DownloadDir: t.TempDir()})
	snap, err := p.Snapshot(ctx)
	if err != nil {
		t.Fatal(err)
	}
	for _, want := range []string{"iframe[f1]:", `[f1:e1] button "Pay in Iframe"`} {
		if !strings.Contains(snap.Text, want) {
			t.Fatalf("missing %q in\n%s", want, snap.Text)
		}
	}
	if f := p.ConsumeSignalsFooter(); !strings.Contains(f, "mfa_detected") {
		t.Fatalf("footer = %q", f)
	}
	if err := p.ClickRef(ctx, "f1:e1"); err != nil {
		t.Fatal(err)
	}
	found := false
	for _, c := range m.Filter("Input.dispatchMouseEvent") {
		if c.SessionID == "child-iframe-1" {
			found = true
		}
	}
	if !found {
		t.Fatal("click was not routed to the child session")
	}
}

func TestBrowserEventsFeedRingBuffersAndSignals(t *testing.T) {
	ctx := context.Background()
	m := loginMock()
	p := NewPage(Options{CDP: m, ArtifactDir: t.TempDir(), DownloadDir: t.TempDir(), RingSize: 2})
	if err := p.Init(ctx); err != nil {
		t.Fatal(err)
	}
	for i, id := range []string{"r1", "r2", "r3"} {
		m.Emit("Network.requestWillBeSent", map[string]any{"requestId": id, "request": map[string]any{
			"url": "https://x.test/" + id, "method": "GET", "headers": map[string]any{"Cookie": "s", "Accept": i},
		}}, "")
	}
	m.Emit("Network.responseReceived", map[string]any{"requestId": "r3", "response": map[string]any{"status": 503}}, "")
	m.Emit("Runtime.consoleAPICalled", map[string]any{"type": "error", "args": []any{map[string]any{"value": "boom"}}}, "")
	m.Emit("Page.windowOpen", map[string]any{"url": "https://pop.test"}, "")

	reqs := p.Requests()
	if len(reqs) != 2 || reqs[0].RequestID != "r2" || reqs[1].Headers["Cookie"] != "[REDACTED]" {
		t.Fatalf("requests = %+v", reqs)
	}
	got, err := p.WaitForResponse(ctx, func(e NetworkLogEntry) bool { return *e.Status >= 500 }, time.Second)
	if err != nil || got.RequestID != "r3" {
		t.Fatalf("waitForResponse = %+v %v", got, err)
	}
	if f := p.ConsumeSignalsFooter(); f != "\n[signals] console_error: boom | popup: Popup opened: https://pop.test" {
		t.Fatalf("footer = %q", f)
	}
	if p.ConsumeSignalsFooter() != "" {
		t.Fatal("footer should drain")
	}
}

func TestHarnessBash(t *testing.T) {
	h := &Harness{Page: NewPage(Options{CDP: loginMock(), ArtifactDir: t.TempDir()})}
	out, err := h.Bash(context.Background(), "echo hi; echo err >&2", t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	if out.Output != "hi\n\nerr\n" {
		t.Fatalf("bash output = %q", out.Output)
	}
	if _, err := h.Bash(context.Background(), "exit 3", t.TempDir()); err == nil {
		t.Fatal("expected non-zero exit error")
	}
	if len(MinimalBrowserMCPTools) != 4 {
		t.Fatal("minimal MCP surface must stay at 4 tools")
	}
}
