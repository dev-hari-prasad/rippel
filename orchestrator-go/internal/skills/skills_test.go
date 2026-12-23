package skills

import (
	"os"
	"path/filepath"
	"strings"
	"testing"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/memory"
)

// Port of evals-fixtures.test.ts "ships 15+ local HTML eval fixtures".
func TestShipsEvalFixtures(t *testing.T) {
	entries, err := os.ReadDir(filepath.Join("..", "..", "..", "evals", "fixtures"))
	if err != nil {
		t.Fatal(err)
	}
	n := 0
	for _, e := range entries {
		if strings.HasSuffix(e.Name(), ".html") {
			n++
		}
	}
	if n < 15 {
		t.Fatalf("only %d HTML fixtures", n)
	}
}

// Port of "loads global and repo Markdown memory and resolves slash skills".
func TestMemoryAndSlashSkills(t *testing.T) {
	tmp := t.TempDir()
	mem := memory.New(filepath.Join(tmp, "global-mem"))
	if _, err := mem.Save(memory.SaveParams{Scope: memory.ScopeGlobal, Name: "conventions.md", Content: "Always run vitest before committing."}); err != nil {
		t.Fatal(err)
	}
	loaded, err := mem.LoadAll("")
	if err != nil {
		t.Fatal(err)
	}
	if got := memory.FormatForPrompt(loaded, 0); !strings.Contains(got, "Always run vitest") {
		t.Fatalf("prompt = %q", got)
	}

	r := NewRunner(filepath.Join(tmp, "skills"))
	skill, prompt := r.Resolve("/qa-staging check login", "")
	if skill == nil || skill.Name != "qa-staging" {
		t.Fatalf("skill = %+v", skill)
	}
	if !strings.Contains(prompt, "page.snapshot()") || !strings.HasSuffix(prompt, "\n\nUser instructions: check login") {
		t.Fatalf("prompt = %q", prompt)
	}
}

func TestCustomSkillsOverrideAndOrder(t *testing.T) {
	tmp := t.TempDir()
	global := filepath.Join(tmp, "g")
	repo := filepath.Join(tmp, "repo")
	write := func(p, body string) {
		_ = os.MkdirAll(filepath.Dir(p), 0o755)
		_ = os.WriteFile(p, []byte(body), 0o644)
	}
	write(filepath.Join(global, "triage-ci", "SKILL.md"), "---\n# Custom triage\nbody")
	write(filepath.Join(repo, ".ripple", "skills", "deploy", "SKILL.md"), "## Deploy it\nsteps")
	_ = os.MkdirAll(filepath.Join(global, "empty"), 0o755)

	list := NewRunner(global).List(repo)
	var names []string
	for _, s := range list {
		names = append(names, s.Name)
	}
	if strings.Join(names, ",") != "qa-staging,triage-ci,release-check,deploy" {
		t.Fatalf("order = %v", names)
	}
	if list[1].Description != "Custom triage" || list[1].FilePath == "builtin" {
		t.Fatalf("override = %+v", list[1])
	}
	if list[3].Description != "Deploy it" {
		t.Fatalf("deploy = %+v", list[3])
	}
	if s, p := NewRunner(global).Resolve("/unknown x", repo); s != nil || p != "/unknown x" {
		t.Fatal("unknown skills must pass through")
	}
	if s, p := NewRunner(global).Resolve("  hello", repo); s != nil || p != "  hello" {
		t.Fatal("plain prompts must pass through untouched")
	}
}

func TestMemoryBudgetAndRepoScope(t *testing.T) {
	tmp := t.TempDir()
	mem := memory.New(filepath.Join(tmp, "g"))
	_, _ = mem.Save(memory.SaveParams{Scope: memory.ScopeGlobal, Name: "a", Content: strings.Repeat("x", 50)})
	_, _ = mem.Save(memory.SaveParams{Scope: memory.ScopeRepo, Name: "b.md", Content: "repo note", RepoPath: tmp})
	files, err := mem.LoadAll(tmp)
	if err != nil || len(files) != 2 || files[0].Name != "a.md" || files[1].Scope != memory.ScopeRepo {
		t.Fatalf("files = %+v %v", files, err)
	}
	out := memory.FormatForPrompt(files, 100)
	if !strings.Contains(out, "[global] a.md") || strings.Contains(out, "repo note") {
		t.Fatalf("budget not applied: %q", out)
	}
	if memory.FormatForPrompt(nil, 0) != "" {
		t.Fatal("empty memory must format to empty string")
	}
}
