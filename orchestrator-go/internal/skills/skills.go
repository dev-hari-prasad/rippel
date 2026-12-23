// Package skills implements the progressive-disclosure SKILL.md runner for
// built-in (/qa-staging, /triage-ci, /release-check), global
// (~/.ripple/skills/<name>/SKILL.md) and repo (<repo>/.ripple/skills) skills.
package skills

import (
	"os"
	"path/filepath"
	"regexp"
	"strings"
)

// Definition is one skill as returned by GET /skills.
type Definition struct {
	Name        string `json:"name"`
	Description string `json:"description"`
	FilePath    string `json:"filePath"`
	Body        string `json:"body"`
}

var builtins = []Definition{
	{
		Name:        "qa-staging",
		Description: "Run an end-to-end staging smoke check in a silent 1440x900 tab.",
		Body:        "1. Open the staging URL in a dedicated Ripple Container.\n2. Run `page.snapshot()` and verify key interactive flows.\n3. Check `page.getErrors()` and `page.getRequests()` for 5xx/console errors.",
	},
	{
		Name:        "triage-ci",
		Description: "Inspect failing CI logs, reproduce locally in worktree, and propose fix.",
		Body:        "1. Read failing CI job output.\n2. Reproduce failure in the isolated `.ripple/worktrees/<thread-id>` worktree.\n3. Patch, re-run tests, and summarize diff.",
	},
	{
		Name:        "release-check",
		Description: "Verify build, tests, and bundle health before tagging a release.",
		Body:        "1. Run `npm test` and typechecks in the worktree.\n2. Verify no secrets or unredacted tokens exist in logs.\n3. Request Final Confirm before pushing tags.",
	},
}

// Runner lists and resolves skills.
type Runner struct {
	globalDir string
}

// NewRunner uses globalDir (default ~/.ripple/skills).
func NewRunner(globalDir string) *Runner {
	if globalDir == "" {
		home, _ := os.UserHomeDir()
		globalDir = filepath.Join(home, ".ripple", "skills")
	}
	return &Runner{globalDir: globalDir}
}

// List returns built-ins overridden by global then repo skills, keeping the
// first-seen position of each name (JS Map semantics).
func (r *Runner) List(repoPath string) []Definition {
	var order []string
	byName := map[string]Definition{}
	set := func(d Definition) {
		if _, ok := byName[d.Name]; !ok {
			order = append(order, d.Name)
		}
		byName[d.Name] = d
	}
	for _, b := range builtins {
		b.FilePath = "builtin"
		set(b)
	}
	dirs := []string{r.globalDir}
	if repoPath != "" {
		dirs = append(dirs, filepath.Join(repoPath, ".ripple", "skills"))
	}
	for _, dir := range dirs {
		entries, err := os.ReadDir(dir)
		if err != nil {
			continue // directory does not exist
		}
		for _, e := range entries {
			if !e.IsDir() {
				continue
			}
			p := filepath.Join(dir, e.Name(), "SKILL.md")
			raw, err := os.ReadFile(p)
			if err != nil {
				continue // no SKILL.md in subdir
			}
			body := string(raw)
			set(Definition{Name: e.Name(), Description: firstLine(body), FilePath: p, Body: body})
		}
	}
	out := make([]Definition, 0, len(order))
	for _, n := range order {
		out = append(out, byName[n])
	}
	return out
}

var wsSplit = regexp.MustCompile(`\s+`)

// Resolve expands a leading `/skill args` into the skill prompt. Unknown or
// non-slash input is returned unchanged with a nil skill.
func (r *Runner) Resolve(input, repoPath string) (*Definition, string) {
	trimmed := strings.TrimSpace(input)
	if !strings.HasPrefix(trimmed, "/") {
		return nil, input
	}
	parts := wsSplit.Split(trimmed[1:], -1)
	cmd, rest := parts[0], parts[1:]
	for _, s := range r.List(repoPath) {
		if s.Name != cmd {
			continue
		}
		s := s
		lines := []string{"[Skill: /" + s.Name + "]"}
		if s.Body != "" {
			lines = append(lines, s.Body)
		}
		if extra := strings.TrimSpace(strings.Join(rest, " ")); extra != "" {
			lines = append(lines, "\nUser instructions: "+extra)
		}
		return &s, strings.Join(lines, "\n")
	}
	return nil, input
}

var headingPrefix = regexp.MustCompile(`^#+\s*`)

func firstLine(md string) string {
	for _, line := range strings.Split(md, "\n") {
		t := strings.TrimSpace(headingPrefix.ReplaceAllString(line, ""))
		if t != "" && !strings.HasPrefix(t, "---") {
			return t
		}
	}
	return "Custom skill"
}
