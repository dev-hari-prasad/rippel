package tools

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strings"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
)

// ApplyPatch applies a multi-file patch in the Codex apply_patch format
// (the format OpenAI models are trained to emit). Independent implementation
// of the grammar documented in openai/codex (Apache-2.0).
type ApplyPatch struct{}

func (ApplyPatch) Kind() Kind { return KindWrite }
func (ApplyPatch) Spec() llm.ToolSpec {
	return spec("apply_patch", `Apply a patch to one or more files. Format:
*** Begin Patch
*** Add File: path/new.txt
+line
*** Update File: path/old.go
*** Move to: path/renamed.go   (optional)
@@ optional anchor line (e.g. a func signature)
 context line
-removed line
+added line
*** Delete File: path/gone.txt
*** End Patch
Use 3 lines of context around each change; paths are workspace-relative.`,
		`{"type":"object","properties":{"patch":{"type":"string"}},"required":["patch"]}`)
}

type hunk struct {
	anchor   string
	old, new []string
	eof      bool
}

type fileOp struct {
	kind   string // add, delete, update
	path   string
	moveTo string
	lines  []string // add
	hunks  []hunk
}

func parsePatch(text string) ([]fileOp, error) {
	lines := strings.Split(strings.ReplaceAll(strings.TrimSpace(text), "\r\n", "\n"), "\n")
	if len(lines) < 2 || strings.TrimSpace(lines[0]) != "*** Begin Patch" || strings.TrimSpace(lines[len(lines)-1]) != "*** End Patch" {
		return nil, errors.New("patch must start with '*** Begin Patch' and end with '*** End Patch'")
	}
	var ops []fileOp
	var cur *fileOp
	var h *hunk
	flushHunk := func() {
		if cur != nil && h != nil && (len(h.old) > 0 || len(h.new) > 0) {
			cur.hunks = append(cur.hunks, *h)
		}
		h = nil
	}
	flushFile := func() {
		flushHunk()
		if cur != nil {
			ops = append(ops, *cur)
		}
		cur = nil
	}
	for i, l := range lines[1 : len(lines)-1] {
		switch {
		case strings.HasPrefix(l, "*** Add File: "):
			flushFile()
			cur = &fileOp{kind: "add", path: strings.TrimSpace(l[len("*** Add File: "):])}
		case strings.HasPrefix(l, "*** Delete File: "):
			flushFile()
			cur = &fileOp{kind: "delete", path: strings.TrimSpace(l[len("*** Delete File: "):])}
		case strings.HasPrefix(l, "*** Update File: "):
			flushFile()
			cur = &fileOp{kind: "update", path: strings.TrimSpace(l[len("*** Update File: "):])}
		case strings.HasPrefix(l, "*** Move to: "):
			if cur == nil || cur.kind != "update" {
				return nil, fmt.Errorf("line %d: Move to outside an Update File", i+2)
			}
			cur.moveTo = strings.TrimSpace(l[len("*** Move to: "):])
		case strings.TrimSpace(l) == "*** End of File":
			if h != nil {
				h.eof = true
			}
		case cur == nil:
			if strings.TrimSpace(l) != "" {
				return nil, fmt.Errorf("line %d: expected a file header, got %q", i+2, l)
			}
		case cur.kind == "add":
			if !strings.HasPrefix(l, "+") {
				return nil, fmt.Errorf("line %d: Add File lines must start with '+'", i+2)
			}
			cur.lines = append(cur.lines, l[1:])
		case cur.kind == "delete":
			return nil, fmt.Errorf("line %d: unexpected content after Delete File", i+2)
		case strings.HasPrefix(l, "@@"):
			flushHunk()
			h = &hunk{anchor: strings.TrimSpace(strings.TrimPrefix(l, "@@"))}
		default:
			if h == nil {
				h = &hunk{}
			}
			switch {
			case strings.HasPrefix(l, "+"):
				h.new = append(h.new, l[1:])
			case strings.HasPrefix(l, "-"):
				h.old = append(h.old, l[1:])
			case strings.HasPrefix(l, " "):
				h.old = append(h.old, l[1:])
				h.new = append(h.new, l[1:])
			case l == "":
				h.old = append(h.old, "")
				h.new = append(h.new, "")
			default:
				return nil, fmt.Errorf("line %d: hunk lines must start with ' ', '+' or '-': %q", i+2, l)
			}
		}
	}
	flushFile()
	if len(ops) == 0 {
		return nil, errors.New("patch contains no file operations")
	}
	return ops, nil
}

// seek finds needle in hay at or after start, trying exact, then
// trailing-space-insensitive, then whitespace-insensitive comparison.
func seek(hay, needle []string, start int, eof bool) int {
	if len(needle) == 0 {
		return start
	}
	norms := []func(string) string{
		func(s string) string { return s },
		func(s string) string { return strings.TrimRight(s, " \t") },
		strings.TrimSpace,
	}
	for _, norm := range norms {
		if eof {
			if i := len(hay) - len(needle); i >= start && matchAt(hay, needle, i, norm) {
				return i
			}
		}
		for i := start; i+len(needle) <= len(hay); i++ {
			if matchAt(hay, needle, i, norm) {
				return i
			}
		}
	}
	return -1
}

func matchAt(hay, needle []string, at int, norm func(string) string) bool {
	for j := range needle {
		if norm(hay[at+j]) != norm(needle[j]) {
			return false
		}
	}
	return true
}

func applyHunks(src string, hunks []hunk) (string, error) {
	trailingNL := strings.HasSuffix(src, "\n")
	lines := strings.Split(strings.TrimSuffix(src, "\n"), "\n")
	if src == "" {
		lines = nil
	}
	cursor := 0
	for n, h := range hunks {
		if h.anchor != "" {
			if i := seek(lines, []string{h.anchor}, cursor, false); i >= 0 {
				cursor = i + 1
			} else if i := seek(lines, []string{h.anchor}, 0, false); i >= 0 {
				cursor = i + 1
			}
		}
		old := h.old
		at := seek(lines, old, cursor, h.eof)
		if at < 0 {
			at = seek(lines, old, 0, h.eof)
		}
		// Models often add a trailing blank context line; retry without it.
		if at < 0 && len(old) > 0 && old[len(old)-1] == "" {
			old = old[:len(old)-1]
			h.new = trimTrailingBlank(h.new)
			at = seek(lines, old, cursor, h.eof)
		}
		if at < 0 {
			return "", fmt.Errorf("hunk %d did not match the file; re-read it and include exact context lines:\n%s", n+1, strings.Join(old, "\n"))
		}
		next := append(append(append([]string{}, lines[:at]...), h.new...), lines[at+len(old):]...)
		cursor = at + len(h.new)
		lines = next
	}
	out := strings.Join(lines, "\n")
	if trailingNL || src == "" {
		out += "\n"
	}
	return out, nil
}

func trimTrailingBlank(s []string) []string {
	if len(s) > 0 && s[len(s)-1] == "" {
		return s[:len(s)-1]
	}
	return s
}

func (ApplyPatch) Run(_ context.Context, env *Env, args json.RawMessage) (string, error) {
	var a struct {
		Patch string `json:"patch"`
		Input string `json:"input"` // alias used by some models
	}
	if err := decode(args, &a); err != nil {
		return "", err
	}
	if a.Patch == "" {
		a.Patch = a.Input
	}
	ops, err := parsePatch(a.Patch)
	if err != nil {
		return "", err
	}
	// Validate and compute everything before touching disk (all-or-nothing).
	type write struct {
		path    string
		content *string // nil = delete
	}
	var writes []write
	var summary []string
	for _, op := range ops {
		p, err := resolveWritable(env.Root, op.path)
		if err != nil {
			return "", err
		}
		switch op.kind {
		case "add":
			if _, err := os.Stat(p); err == nil {
				return "", fmt.Errorf("Add File: %s already exists (use Update File)", op.path)
			}
			c := strings.Join(op.lines, "\n") + "\n"
			writes = append(writes, write{p, &c})
			summary = append(summary, "A "+display(env.Root, p))
		case "delete":
			if _, err := os.Stat(p); err != nil {
				return "", fmt.Errorf("Delete File: %w", err)
			}
			writes = append(writes, write{p, nil})
			summary = append(summary, "D "+display(env.Root, p))
		case "update":
			raw, err := os.ReadFile(p)
			if err != nil {
				return "", fmt.Errorf("Update File: %w", err)
			}
			c, err := applyHunks(string(raw), op.hunks)
			if err != nil {
				return "", fmt.Errorf("%s: %w", op.path, err)
			}
			if op.moveTo != "" {
				dst, err := resolveWritable(env.Root, op.moveTo)
				if err != nil {
					return "", err
				}
				writes = append(writes, write{dst, &c}, write{p, nil})
				summary = append(summary, "R "+display(env.Root, p)+" -> "+display(env.Root, dst))
			} else {
				writes = append(writes, write{p, &c})
				summary = append(summary, "M "+display(env.Root, p))
			}
		}
	}
	for _, w := range writes {
		if w.content == nil {
			if err := os.Remove(w.path); err != nil {
				return "", err
			}
			continue
		}
		if err := os.MkdirAll(filepath.Dir(w.path), 0o755); err != nil {
			return "", err
		}
		if err := os.WriteFile(w.path, []byte(*w.content), 0o644); err != nil {
			return "", err
		}
	}
	return "Applied patch:\n" + strings.Join(summary, "\n"), nil
}
