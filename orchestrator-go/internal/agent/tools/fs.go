package tools

import (
	"bufio"
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strings"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
)

const (
	readDefaultLimit = 2000
	readMaxLineLen   = 2000
	readMaxBytes     = 256 << 10
	listMax          = 200
)

// Read returns numbered file lines, or a directory listing.
type Read struct{}

func (Read) Kind() Kind { return KindRead }
func (Read) Spec() llm.ToolSpec {
	return spec("read", "Read a file (numbered lines, like cat -n) or list a directory. Use offset/limit to page through large files.",
		`{"type":"object","properties":{"path":{"type":"string","description":"File or directory path, relative to the workspace or absolute"},"offset":{"type":"integer","description":"1-based first line"},"limit":{"type":"integer","description":"Max lines (default 2000)"}},"required":["path"]}`)
}

func (Read) Run(_ context.Context, env *Env, args json.RawMessage) (string, error) {
	var a struct {
		Path   string `json:"path"`
		Offset int    `json:"offset"`
		Limit  int    `json:"limit"`
	}
	if err := decode(args, &a); err != nil {
		return "", err
	}
	p := resolve(env.Root, a.Path)
	st, err := os.Stat(p)
	if err != nil {
		return "", err
	}
	if st.IsDir() {
		entries, err := os.ReadDir(p)
		if err != nil {
			return "", err
		}
		var b strings.Builder
		for i, e := range entries {
			if i == listMax {
				fmt.Fprintf(&b, "…and %d more\n", len(entries)-listMax)
				break
			}
			name := e.Name()
			if e.IsDir() {
				name += "/"
			}
			b.WriteString(name + "\n")
		}
		if b.Len() == 0 {
			return "(empty directory)", nil
		}
		return b.String(), nil
	}
	f, err := os.Open(p)
	if err != nil {
		return "", err
	}
	defer f.Close()
	head := make([]byte, 8000)
	n, _ := f.Read(head)
	if bytes.IndexByte(head[:n], 0) >= 0 {
		return fmt.Sprintf("(binary file, %d bytes)", st.Size()), nil
	}
	if _, err := f.Seek(0, 0); err != nil {
		return "", err
	}
	offset := max(a.Offset, 1)
	limit := a.Limit
	if limit <= 0 {
		limit = readDefaultLimit
	}
	sc := bufio.NewScanner(f)
	sc.Buffer(make([]byte, 0, 64<<10), 16<<20)
	var b strings.Builder
	line, shown := 0, 0
	for sc.Scan() {
		line++
		if line < offset {
			continue
		}
		if shown == limit || b.Len() > readMaxBytes {
			fmt.Fprintf(&b, "…(more lines; continue with offset=%d)\n", line)
			return b.String(), nil
		}
		t := sc.Text()
		if len(t) > readMaxLineLen {
			t = t[:readMaxLineLen] + "…"
		}
		fmt.Fprintf(&b, "%6d\t%s\n", line, t)
		shown++
	}
	if err := sc.Err(); err != nil {
		return "", err
	}
	if line == 0 {
		return "(empty file)", nil
	}
	if shown == 0 {
		return fmt.Sprintf("(file has %d lines; offset %d is past the end)", line, offset), nil
	}
	return b.String(), nil
}

// Write creates or overwrites a file inside the workspace.
type Write struct{}

func (Write) Kind() Kind { return KindWrite }
func (Write) Spec() llm.ToolSpec {
	return spec("write", "Create or overwrite a file with the full content. Prefer edit/apply_patch for changes to existing files.",
		`{"type":"object","properties":{"path":{"type":"string"},"content":{"type":"string"}},"required":["path","content"]}`)
}

func (Write) Run(_ context.Context, env *Env, args json.RawMessage) (string, error) {
	var a struct{ Path, Content string }
	if err := decode(args, &a); err != nil {
		return "", err
	}
	p, err := resolveWritable(env.Root, a.Path)
	if err != nil {
		return "", err
	}
	_, statErr := os.Stat(p)
	if err := os.MkdirAll(filepath.Dir(p), 0o755); err != nil {
		return "", err
	}
	if err := os.WriteFile(p, []byte(a.Content), 0o644); err != nil {
		return "", err
	}
	verb := "Updated"
	if errors.Is(statErr, os.ErrNotExist) {
		verb = "Created"
	}
	return fmt.Sprintf("%s %s (%d lines)", verb, display(env.Root, p), strings.Count(a.Content, "\n")+1), nil
}

// Edit replaces an exact string in a file.
type Edit struct{}

func (Edit) Kind() Kind { return KindWrite }
func (Edit) Spec() llm.ToolSpec {
	return spec("edit", "Replace old_string with new_string in a file. old_string must match exactly (including indentation) and be unique unless replace_all is true. An empty old_string on a missing file creates it.",
		`{"type":"object","properties":{"path":{"type":"string"},"old_string":{"type":"string"},"new_string":{"type":"string"},"replace_all":{"type":"boolean"}},"required":["path","old_string","new_string"]}`)
}

func (Edit) Run(_ context.Context, env *Env, args json.RawMessage) (string, error) {
	var a struct {
		Path       string `json:"path"`
		Old        string `json:"old_string"`
		New        string `json:"new_string"`
		ReplaceAll bool   `json:"replace_all"`
	}
	if err := decode(args, &a); err != nil {
		return "", err
	}
	p, err := resolveWritable(env.Root, a.Path)
	if err != nil {
		return "", err
	}
	raw, err := os.ReadFile(p)
	if errors.Is(err, os.ErrNotExist) && a.Old == "" {
		return Write{}.Run(context.Background(), env, mustJSON(map[string]string{"path": a.Path, "content": a.New}))
	}
	if err != nil {
		return "", err
	}
	if a.Old == a.New {
		return "", errors.New("old_string and new_string are identical")
	}
	src := string(raw)
	n := strings.Count(src, a.Old)
	switch {
	case a.Old == "":
		return "", errors.New("old_string is empty but the file exists; use write to replace it")
	case n == 0:
		return "", fmt.Errorf("old_string not found in %s; re-read the file and copy the text exactly", display(env.Root, p))
	case n > 1 && !a.ReplaceAll:
		return "", fmt.Errorf("old_string matches %d places in %s; add surrounding context or set replace_all", n, display(env.Root, p))
	}
	out := strings.Replace(src, a.Old, a.New, map[bool]int{true: -1, false: 1}[a.ReplaceAll])
	if err := os.WriteFile(p, []byte(out), 0o644); err != nil {
		return "", err
	}
	return fmt.Sprintf("Edited %s (%d replacement%s)", display(env.Root, p), map[bool]int{true: n, false: 1}[a.ReplaceAll], plural(n, a.ReplaceAll)), nil
}

func plural(n int, all bool) string {
	if all && n != 1 {
		return "s"
	}
	return ""
}

func mustJSON(v any) json.RawMessage {
	b, _ := json.Marshal(v)
	return b
}

// Glob finds files by pattern (supports **), newest first.
type Glob struct{}

func (Glob) Kind() Kind { return KindRead }
func (Glob) Spec() llm.ToolSpec {
	return spec("glob", "Find files by glob pattern (e.g. **/*.go, src/**/test_*.py). Results are newest first; .git/node_modules are skipped.",
		`{"type":"object","properties":{"pattern":{"type":"string"},"path":{"type":"string","description":"Directory to search (default workspace)"}},"required":["pattern"]}`)
}

func (Glob) Run(ctx context.Context, env *Env, args json.RawMessage) (string, error) {
	var a struct{ Pattern, Path string }
	if err := decode(args, &a); err != nil {
		return "", err
	}
	base := resolve(env.Root, a.Path)
	re, err := globRegexp(a.Pattern)
	if err != nil {
		return "", err
	}
	var hits []string
	mt := map[string]int64{}
	err = walkFiles(ctx, base, func(p string, info os.FileInfo) bool {
		rel, _ := filepath.Rel(base, p)
		if re.MatchString(filepath.ToSlash(rel)) {
			hits = append(hits, p)
			mt[p] = info.ModTime().UnixNano()
		}
		return len(hits) < 5000
	})
	if err != nil {
		return "", err
	}
	if len(hits) == 0 {
		return "No files matched.", nil
	}
	sortByMtime(hits, mt)
	var b strings.Builder
	for i, h := range hits {
		if i == listMax {
			fmt.Fprintf(&b, "…%d more (narrow the pattern)\n", len(hits)-listMax)
			break
		}
		b.WriteString(display(env.Root, h) + "\n")
	}
	return b.String(), nil
}

// globRegexp converts a glob with **, *, ?, {a,b} into an anchored regexp.
// A pattern without "/" matches the base name at any depth.
func globRegexp(g string) (*regexp.Regexp, error) {
	if !strings.Contains(g, "/") {
		g = "**/" + g
	}
	var b strings.Builder
	b.WriteString("^")
	for i := 0; i < len(g); i++ {
		c := g[i]
		switch {
		case c == '*' && i+1 < len(g) && g[i+1] == '*':
			i++
			if i+1 < len(g) && g[i+1] == '/' {
				i++
				b.WriteString("(?:.*/)?")
			} else {
				b.WriteString(".*")
			}
		case c == '*':
			b.WriteString("[^/]*")
		case c == '?':
			b.WriteString("[^/]")
		case c == '{':
			b.WriteString("(?:")
		case c == '}':
			b.WriteString(")")
		case c == ',':
			b.WriteString("|")
		default:
			b.WriteString(regexp.QuoteMeta(string(c)))
		}
	}
	b.WriteString("$")
	return regexp.Compile(b.String())
}

// Grep searches file contents with a regular expression (ripgrep when available).
type Grep struct{}

func (Grep) Kind() Kind { return KindRead }
func (Grep) Spec() llm.ToolSpec {
	return spec("grep", "Search file contents with a regular expression. Returns path:line:text matches (max 200). Use include to filter files by glob.",
		`{"type":"object","properties":{"pattern":{"type":"string"},"path":{"type":"string"},"include":{"type":"string","description":"Glob filter, e.g. *.ts"},"ignore_case":{"type":"boolean"}},"required":["pattern"]}`)
}

const grepMax = 200

func (Grep) Run(ctx context.Context, env *Env, args json.RawMessage) (string, error) {
	var a struct {
		Pattern    string `json:"pattern"`
		Path       string `json:"path"`
		Include    string `json:"include"`
		IgnoreCase bool   `json:"ignore_case"`
	}
	if err := decode(args, &a); err != nil {
		return "", err
	}
	base := resolve(env.Root, a.Path)
	if rg, err := exec.LookPath("rg"); err == nil {
		argv := []string{"--line-number", "--no-heading", "--color=never", "--max-columns=300", "-m", "50"}
		if a.IgnoreCase {
			argv = append(argv, "-i")
		}
		if a.Include != "" {
			argv = append(argv, "-g", a.Include)
		}
		argv = append(argv, "-e", a.Pattern, base)
		out, err := exec.CommandContext(ctx, rg, argv...).Output()
		var ee *exec.ExitError
		if errors.As(err, &ee) && ee.ExitCode() == 1 {
			return "No matches.", nil
		}
		if err != nil {
			return "", fmt.Errorf("rg: %w", err)
		}
		return formatGrep(env.Root, strings.Split(strings.TrimRight(string(out), "\n"), "\n")), nil
	}
	expr := a.Pattern
	if a.IgnoreCase {
		expr = "(?i)" + expr
	}
	re, err := regexp.Compile(expr)
	if err != nil {
		return "", err
	}
	var inc *regexp.Regexp
	if a.Include != "" {
		if inc, err = globRegexp(a.Include); err != nil {
			return "", err
		}
	}
	var lines []string
	err = walkFiles(ctx, base, func(p string, info os.FileInfo) bool {
		if inc != nil {
			rel, _ := filepath.Rel(base, p)
			if !inc.MatchString(filepath.ToSlash(rel)) {
				return true
			}
		}
		if info.Size() > 4<<20 {
			return true
		}
		raw, err := os.ReadFile(p)
		if err != nil || bytes.IndexByte(raw[:min(len(raw), 8000)], 0) >= 0 {
			return true
		}
		for i, l := range strings.Split(string(raw), "\n") {
			if re.MatchString(l) {
				if len(l) > 300 {
					l = l[:300] + "…"
				}
				lines = append(lines, fmt.Sprintf("%s:%d:%s", p, i+1, l))
				if len(lines) > grepMax {
					return false
				}
			}
		}
		return true
	})
	if err != nil {
		return "", err
	}
	if len(lines) == 0 {
		return "No matches.", nil
	}
	return formatGrep(env.Root, lines), nil
}

func formatGrep(root string, lines []string) string {
	var b strings.Builder
	for i, l := range lines {
		if i == grepMax {
			fmt.Fprintf(&b, "…%d more matches (narrow the search)\n", len(lines)-grepMax)
			break
		}
		if strings.HasPrefix(l, root+string(filepath.Separator)) {
			l = l[len(root)+1:]
		}
		b.WriteString(l + "\n")
	}
	return b.String()
}
