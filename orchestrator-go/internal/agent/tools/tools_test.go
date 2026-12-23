package tools

import (
	"context"
	"encoding/json"
	"errors"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/cdp/cdptest"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/ripplewright"
)

func run(t *testing.T, tool Tool, env *Env, args string) (string, error) {
	t.Helper()
	return tool.Run(context.Background(), env, json.RawMessage(args))
}

func ws(t *testing.T, files map[string]string) *Env {
	t.Helper()
	root := t.TempDir()
	root, _ = filepath.EvalSymlinks(root)
	for p, c := range files {
		full := filepath.Join(root, p)
		_ = os.MkdirAll(filepath.Dir(full), 0o755)
		if err := os.WriteFile(full, []byte(c), 0o644); err != nil {
			t.Fatal(err)
		}
	}
	return &Env{Root: root}
}

func file(t *testing.T, env *Env, p string) string {
	t.Helper()
	b, err := os.ReadFile(filepath.Join(env.Root, p))
	if err != nil {
		t.Fatal(err)
	}
	return string(b)
}

func TestApplyPatchAddUpdateMoveDelete(t *testing.T) {
	env := ws(t, map[string]string{
		"a.go":   "package a\n\nfunc A() int {\n\treturn 1\n}\n\nfunc B() int {\n\treturn 2\n}\n",
		"old.md": "x\n",
		"gone":   "bye\n",
	})
	patch := `*** Begin Patch
*** Add File: new/n.txt
+hello
+world
*** Update File: a.go
@@ func B() int {
-	return 2
+	return 22
*** Update File: old.md
*** Move to: docs/new.md
@@
-x
+y
*** Delete File: gone
*** End Patch`
	out, err := run(t, ApplyPatch{}, env, string(mustJSON(map[string]string{"patch": patch})))
	if err != nil {
		t.Fatal(err)
	}
	if !strings.Contains(out, "A new/n.txt") || !strings.Contains(out, "R old.md -> docs/new.md") {
		t.Fatalf("summary %q", out)
	}
	if got := file(t, env, "a.go"); !strings.Contains(got, "return 22") || !strings.Contains(got, "return 1\n") {
		t.Fatalf("a.go = %q", got)
	}
	if file(t, env, "new/n.txt") != "hello\nworld\n" || file(t, env, "docs/new.md") != "y\n" {
		t.Fatal("add/move content")
	}
	for _, p := range []string{"gone", "old.md"} {
		if _, err := os.Stat(filepath.Join(env.Root, p)); !os.IsNotExist(err) {
			t.Fatalf("%s should be gone", p)
		}
	}
}

func TestApplyPatchFuzzyAndAtomic(t *testing.T) {
	env := ws(t, map[string]string{"f.py": "def f():    \n    return 1\n", "g.py": "keep\n"})
	// Context has no trailing spaces; file does → whitespace-tolerant match.
	ok := "*** Begin Patch\n*** Update File: f.py\n def f():\n-    return 1\n+    return 2\n*** End Patch"
	if _, err := run(t, ApplyPatch{}, env, string(mustJSON(map[string]string{"patch": ok}))); err != nil {
		t.Fatal(err)
	}
	if !strings.Contains(file(t, env, "f.py"), "return 2") {
		t.Fatal("fuzzy update failed")
	}
	// Second hunk fails → nothing (including g.py) is written.
	bad := "*** Begin Patch\n*** Update File: g.py\n-keep\n+changed\n*** Update File: f.py\n-nope\n+x\n*** End Patch"
	if _, err := run(t, ApplyPatch{}, env, string(mustJSON(map[string]string{"patch": bad}))); err == nil || !strings.Contains(err.Error(), "did not match") {
		t.Fatalf("expected mismatch, got %v", err)
	}
	if file(t, env, "g.py") != "keep\n" {
		t.Fatal("patch must be all-or-nothing")
	}
	if _, err := run(t, ApplyPatch{}, env, `{"patch":"*** Update File: x"}`); err == nil {
		t.Fatal("missing envelope must fail")
	}
}

func TestWritesConfinedToWorkspace(t *testing.T) {
	env := ws(t, nil)
	outside := t.TempDir()
	_ = os.Symlink(outside, filepath.Join(env.Root, "link"))
	for _, p := range []string{"../escape.txt", filepath.Join(outside, "abs.txt"), "link/through.txt"} {
		_, err := run(t, Write{}, env, string(mustJSON(map[string]string{"path": p, "content": "x"})))
		if !errors.Is(err, ErrOutsideWorkspace) {
			t.Fatalf("write %s: %v", p, err)
		}
	}
	if out, err := run(t, Write{}, env, `{"path":"sub/dir/ok.txt","content":"a\nb"}`); err != nil || !strings.HasPrefix(out, "Created sub/dir/ok.txt") {
		t.Fatalf("%q %v", out, err)
	}
}

func TestEditAndRead(t *testing.T) {
	env := ws(t, map[string]string{"x.txt": "alpha\nbeta\nalpha\n", "bin": "a\x00b"})
	if _, err := run(t, Edit{}, env, `{"path":"x.txt","old_string":"alpha","new_string":"A"}`); err == nil || !strings.Contains(err.Error(), "matches 2 places") {
		t.Fatalf("ambiguous edit: %v", err)
	}
	if _, err := run(t, Edit{}, env, `{"path":"x.txt","old_string":"zzz","new_string":"A"}`); err == nil {
		t.Fatal("missing old_string must fail")
	}
	if _, err := run(t, Edit{}, env, `{"path":"x.txt","old_string":"alpha","new_string":"A","replace_all":true}`); err != nil {
		t.Fatal(err)
	}
	if file(t, env, "x.txt") != "A\nbeta\nA\n" {
		t.Fatal(file(t, env, "x.txt"))
	}
	out, _ := run(t, Read{}, env, `{"path":"x.txt","offset":2,"limit":1}`)
	if out != "     2\tbeta\n…(more lines; continue with offset=3)\n" {
		t.Fatalf("read paging %q", out)
	}
	if out, _ := run(t, Read{}, env, `{"path":"bin"}`); !strings.HasPrefix(out, "(binary file") {
		t.Fatal(out)
	}
	if out, _ := run(t, Read{}, env, `{"path":"."}`); !strings.Contains(out, "x.txt") {
		t.Fatal(out)
	}
	if _, err := run(t, Edit{}, env, `{"path":"new.txt","old_string":"","new_string":"fresh"}`); err != nil || file(t, env, "new.txt") != "fresh" {
		t.Fatalf("create via edit: %v", err)
	}
}

func TestGlobAndGrep(t *testing.T) {
	env := ws(t, map[string]string{
		"src/a.go": "func Alpha() {}\n", "src/deep/b.go": "// TODO beta\n", "README.md": "todo list\n",
		"node_modules/x/c.go": "func Alpha() {}\n",
	})
	out, _ := run(t, Glob{}, env, `{"pattern":"**/*.go"}`)
	if !strings.Contains(out, "src/a.go") || !strings.Contains(out, "src/deep/b.go") || strings.Contains(out, "node_modules") {
		t.Fatalf("glob %q", out)
	}
	if out, _ := run(t, Glob{}, env, `{"pattern":"*.{md,txt}"}`); strings.TrimSpace(out) != "README.md" {
		t.Fatalf("brace glob %q", out)
	}
	out, err := run(t, Grep{}, env, `{"pattern":"todo","ignore_case":true,"include":"*.go"}`)
	if err != nil || !strings.Contains(out, "src/deep/b.go:1:") || strings.Contains(out, "README") {
		t.Fatalf("grep %q %v", out, err)
	}
	if out, _ := run(t, Grep{}, env, `{"pattern":"nomatchhere"}`); out != "No matches." {
		t.Fatal(out)
	}
}

func TestShell(t *testing.T) {
	env := ws(t, nil)
	out, err := run(t, Shell{}, env, `{"command":"echo out; echo err >&2; exit 3"}`)
	if err != nil || !strings.Contains(out, "out") || !strings.Contains(out, "err") || !strings.Contains(out, "[exit code 3") {
		t.Fatalf("%q %v", out, err)
	}
	start := time.Now()
	out, _ = run(t, Shell{}, env, `{"command":"sleep 30 & sleep 30; echo never","timeout_ms":300}`)
	if !strings.Contains(out, "timed out") || time.Since(start) > 5*time.Second {
		t.Fatalf("timeout %q after %s", out, time.Since(start))
	}
	out, _ = run(t, Shell{}, env, `{"command":"yes line | head -c 200000"}`)
	if len(out) > 40<<10 || !strings.Contains(out, "omitted") {
		t.Fatalf("truncation len=%d", len(out))
	}
}

type staticPages struct{ p *ripplewright.Page }

func (s staticPages) Page(context.Context) (*ripplewright.Page, error) { return s.p, nil }

func TestBrowserToolsDriveRipplewright(t *testing.T) {
	m := cdptest.New(func(c cdptest.Call) any {
		switch c.Method {
		case "Accessibility.getFullAXTree":
			return map[string]any{"nodes": []any{cdptest.AXNode("1", "RootWebArea", "", 0, "2"), cdptest.AXNode("2", "button", "Sign in", 7)}}
		case "DOMSnapshot.captureSnapshot":
			return map[string]any{"strings": []string{"BUTTON"}, "documents": []any{map[string]any{
				"nodes":  map[string]any{"backendNodeId": []int{7}, "nodeName": []int{0}, "attributes": [][]int{{}}, "isClickable": map[string]any{"index": []int{0}}},
				"layout": map[string]any{"nodeIndex": []int{0}, "bounds": [][]float64{{0, 0, 10, 10}}}}}}
		case "Runtime.evaluate":
			return map[string]any{"result": map[string]any{"value": map[string]any{"url": "https://app.test/", "title": "App"}}}
		}
		return nil
	})
	page := ripplewright.NewPage(ripplewright.Options{CDP: m, ArtifactDir: t.TempDir(), DownloadDir: t.TempDir()})
	tools := Browser{Pages: staticPages{page}}.Tools()
	env := ws(t, nil)

	snap, err := run(t, tools[0], env, `{}`)
	if err != nil || !strings.Contains(snap, `[f0:e1] button "Sign in"`) {
		t.Fatalf("%q %v", snap, err)
	}
	out, err := run(t, tools[1], env, `{"action":"click","ref":"f0:e1"}`)
	if err != nil || !strings.HasPrefix(out, "Done (click).") || len(m.Filter("Input.dispatchMouseEvent")) != 3 {
		t.Fatalf("%q %v", out, err)
	}
	if _, err := run(t, tools[1], env, `{"action":"goto","url":"example.com"}`); err != nil {
		t.Fatal(err)
	}
	if nav := m.Filter("Page.navigate"); len(nav) != 1 || nav[0].Params["url"] != "https://example.com" {
		t.Fatalf("navigate %+v", nav)
	}
	if _, err := run(t, Browser{}.Tools()[0], env, `{}`); err == nil {
		t.Fatal("no browser must error clearly")
	}
}

func TestWebFetchHTMLAndSSRF(t *testing.T) {
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "text/html; charset=utf-8")
		_, _ = w.Write([]byte(`<!doctype html><html><head><title>Hello &amp; World</title><script>alert(1)</script><style>body{color:red}</style></head><body><h1>Heading</h1><p>First paragraph.</p></body></html>`))
	}))
	defer srv.Close()

	env := ws(t, nil)
	// Private/loopback IPs are blocked by default.
	if _, err := run(t, WebFetch{}, env, string(mustJSON(map[string]string{"url": srv.URL}))); err == nil || !strings.Contains(err.Error(), "blocked") {
		t.Fatalf("expected loopback blocked, got %v", err)
	}
	// Explicitly allowed host succeeds and strips HTML.
	out, err := run(t, WebFetch{AllowedHosts: []string{"127.0.0.1"}}, env, string(mustJSON(map[string]any{"url": srv.URL})))
	if err != nil {
		t.Fatal(err)
	}
	if !strings.Contains(out, "Title: Hello & World") || !strings.Contains(out, "Heading") || !strings.Contains(out, "First paragraph.") {
		t.Fatalf("unexpected web_fetch output: %q", out)
	}
	if strings.Contains(out, "alert(1)") || strings.Contains(out, "color:red") {
		t.Fatalf("script/style should be stripped: %q", out)
	}
}
