// Package tools is the Ripple agent's tool suite: shell, file read/write/edit,
// apply_patch, glob/grep, todo planning and a compact browser surface over
// Ripplewright. Every tool returns plain text sized for a model context.
package tools

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"sort"
	"strings"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
)

// Kind drives the approval policy.
type Kind string

const (
	KindRead    Kind = "read"    // never needs approval
	KindWrite   Kind = "write"   // edits inside the workspace
	KindExec    Kind = "exec"    // arbitrary commands
	KindBrowser Kind = "browser" // acts on web pages
)

// Env is the per-turn execution environment.
type Env struct {
	Root string // workspace root (thread worktree or repo)
	// OnTodo receives todo_write updates for the UI.
	OnTodo func(items []TodoItem)
}

// Tool is one callable tool.
type Tool interface {
	Spec() llm.ToolSpec
	Kind() Kind
	Run(ctx context.Context, env *Env, args json.RawMessage) (string, error)
}

// Registry holds tools in registration order.
type Registry struct {
	order  []string
	byName map[string]Tool
}

// NewRegistry registers tools.
func NewRegistry(ts ...Tool) *Registry {
	r := &Registry{byName: map[string]Tool{}}
	for _, t := range ts {
		r.Add(t)
	}
	return r
}

// Add registers or replaces a tool.
func (r *Registry) Add(t Tool) {
	n := t.Spec().Name
	if _, ok := r.byName[n]; !ok {
		r.order = append(r.order, n)
	}
	r.byName[n] = t
}

// Get returns a tool by name.
func (r *Registry) Get(name string) (Tool, bool) {
	t, ok := r.byName[name]
	return t, ok
}

// Specs lists tool specs for the model.
func (r *Registry) Specs() []llm.ToolSpec {
	out := make([]llm.ToolSpec, 0, len(r.order))
	for _, n := range r.order {
		out = append(out, r.byName[n].Spec())
	}
	return out
}

// Remove deletes a tool by name if present.
func (r *Registry) Remove(name string) {
	if _, ok := r.byName[name]; !ok {
		return
	}
	delete(r.byName, name)
	for i, n := range r.order {
		if n == name {
			r.order = append(r.order[:i], r.order[i+1:]...)
			break
		}
	}
}

// Default returns the coding tool suite.
func Default() *Registry {
	return NewRegistry(Shell{}, Read{}, Write{}, Edit{}, ApplyPatch{}, Glob{}, Grep{}, TodoWrite{}, WebFetch{})
}

// --- helpers ---------------------------------------------------------------

func spec(name, desc, params string) llm.ToolSpec {
	return llm.ToolSpec{Name: name, Description: desc, Parameters: json.RawMessage(params)}
}

func decode(args json.RawMessage, v any) error {
	if len(args) == 0 {
		args = json.RawMessage("{}")
	}
	if err := json.Unmarshal(args, v); err != nil {
		return fmt.Errorf("invalid arguments: %w", err)
	}
	return nil
}

// resolve returns an absolute, cleaned path for p relative to root.
func resolve(root, p string) string {
	if p == "" {
		p = "."
	}
	if strings.HasPrefix(p, "~/") {
		if h, err := os.UserHomeDir(); err == nil {
			p = filepath.Join(h, p[2:])
		}
	}
	if !filepath.IsAbs(p) {
		p = filepath.Join(root, p)
	}
	return filepath.Clean(p)
}

// ErrOutsideWorkspace blocks writes that escape the workspace.
var ErrOutsideWorkspace = errors.New("path is outside the workspace")

// resolveWritable resolves p and requires it to stay inside root, following
// symlinks of the deepest existing ancestor.
func resolveWritable(root, p string) (string, error) {
	abs := resolve(root, p)
	realRoot, err := filepath.EvalSymlinks(root)
	if err != nil {
		realRoot = filepath.Clean(root)
	}
	probe := abs
	var suffix []string
	for {
		if r, err := filepath.EvalSymlinks(probe); err == nil {
			parts := append([]string{r}, suffix...)
			real := filepath.Join(parts...)
			rel, err := filepath.Rel(realRoot, real)
			if err != nil || rel == ".." || strings.HasPrefix(rel, ".."+string(filepath.Separator)) {
				return "", fmt.Errorf("%w: %s", ErrOutsideWorkspace, p)
			}
			return abs, nil
		}
		parent := filepath.Dir(probe)
		if parent == probe {
			return "", fmt.Errorf("%w: %s", ErrOutsideWorkspace, p)
		}
		suffix = append([]string{filepath.Base(probe)}, suffix...)
		probe = parent
	}
}

// display renders a path relative to root when inside it.
func display(root, abs string) string {
	if rel, err := filepath.Rel(root, abs); err == nil && !strings.HasPrefix(rel, "..") {
		return rel
	}
	return abs
}

// Truncate keeps the head and tail of s within max bytes.
func Truncate(s string, max int) string {
	if len(s) <= max {
		return s
	}
	half := max / 2
	head, tail := s[:half], s[len(s)-half:]
	for !validStart(tail) && len(tail) > 0 {
		tail = tail[1:]
	}
	omitted := len(s) - len(head) - len(tail)
	lines := strings.Count(s[len(head):len(s)-len(tail)], "\n")
	return fmt.Sprintf("%s\n\n…[%d bytes / %d lines omitted]…\n\n%s", strings.ToValidUTF8(head, ""), omitted, lines, tail)
}

func validStart(s string) bool { return len(s) == 0 || s[0]&0xC0 != 0x80 }

var skipDirs = map[string]bool{".git": true, "node_modules": true, ".ripple": true, "dist": true, "build": true, ".next": true, "vendor": true, "__pycache__": true, ".venv": true}

// walkFiles visits regular files under dir, skipping heavy/vendored dirs.
func walkFiles(ctx context.Context, dir string, fn func(path string, info os.FileInfo) bool) error {
	return filepath.Walk(dir, func(p string, info os.FileInfo, err error) error {
		if ctx.Err() != nil {
			return ctx.Err()
		}
		if err != nil {
			return nil
		}
		if info.IsDir() {
			if p != dir && skipDirs[info.Name()] {
				return filepath.SkipDir
			}
			return nil
		}
		if !info.Mode().IsRegular() {
			return nil
		}
		if !fn(p, info) {
			return filepath.SkipAll
		}
		return nil
	})
}

func sortByMtime(paths []string, mt map[string]int64) {
	sort.SliceStable(paths, func(i, j int) bool { return mt[paths[i]] > mt[paths[j]] })
}
