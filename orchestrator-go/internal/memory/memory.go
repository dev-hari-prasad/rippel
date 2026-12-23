// Package memory loads plain editable Markdown memory files from
// ~/.ripple/memory/ and <repo>/.ripple/memory/ for injection into every
// provider's system context.
package memory

import (
	"errors"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	"strings"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
)

// Scope is "global" or "repo".
type Scope string

const (
	ScopeGlobal Scope = "global"
	ScopeRepo   Scope = "repo"
)

// File is one loaded memory file.
type File struct {
	Scope    Scope  `json:"scope"`
	Name     string `json:"name"`
	FilePath string `json:"filePath"`
	Content  string `json:"content"`
}

// Store reads and writes memory files.
type Store struct {
	globalDir string
}

// New uses globalDir (default ~/.ripple/memory).
func New(globalDir string) *Store {
	if globalDir == "" {
		home, _ := os.UserHomeDir()
		globalDir = filepath.Join(home, ".ripple", "memory")
	}
	return &Store{globalDir: globalDir}
}

func readDirMD(dir string, scope Scope) ([]File, error) {
	entries, err := os.ReadDir(dir)
	if errors.Is(err, fs.ErrNotExist) {
		return nil, nil
	}
	if err != nil {
		return nil, fmt.Errorf("read memory dir: %w", err)
	}
	var files []File
	for _, e := range entries {
		if !e.Type().IsRegular() || !strings.HasSuffix(e.Name(), ".md") {
			continue
		}
		p := filepath.Join(dir, e.Name())
		raw, err := os.ReadFile(p)
		if err != nil {
			return nil, fmt.Errorf("read memory file: %w", err)
		}
		files = append(files, File{Scope: scope, Name: e.Name(), FilePath: p, Content: string(raw)})
	}
	return files, nil
}

// LoadAll returns global files followed by repo files (if repoPath is set).
func (s *Store) LoadAll(repoPath string) ([]File, error) {
	files, err := readDirMD(s.globalDir, ScopeGlobal)
	if err != nil {
		return nil, err
	}
	if repoPath != "" {
		repo, err := readDirMD(filepath.Join(repoPath, ".ripple", "memory"), ScopeRepo)
		if err != nil {
			return nil, err
		}
		files = append(files, repo...)
	}
	return files, nil
}

// SaveParams are the inputs of Save.
type SaveParams struct {
	Scope    Scope
	Name     string
	Content  string
	RepoPath string
}

// Save writes a memory file, appending .md when missing.
func (s *Store) Save(p SaveParams) (string, error) {
	dir := s.globalDir
	if p.Scope != ScopeGlobal {
		repo := p.RepoPath
		if repo == "" {
			wd, err := os.Getwd()
			if err != nil {
				return "", err
			}
			repo = wd
		}
		dir = filepath.Join(repo, ".ripple", "memory")
	}
	if err := os.MkdirAll(dir, 0o755); err != nil {
		return "", fmt.Errorf("create memory dir: %w", err)
	}
	name := p.Name
	if !strings.HasSuffix(name, ".md") {
		name += ".md"
	}
	path := filepath.Join(dir, name)
	if err := os.WriteFile(path, []byte(p.Content), 0o644); err != nil {
		return "", fmt.Errorf("write memory file: %w", err)
	}
	return path, nil
}

// DefaultMaxChars is the default prompt budget for FormatForPrompt.
const DefaultMaxChars = 6000

// FormatForPrompt renders files into a "## Ripple Local Memory" block capped
// at maxChars (UTF-16 units, like the TS implementation).
func FormatForPrompt(files []File, maxChars int) string {
	if len(files) == 0 {
		return ""
	}
	if maxChars <= 0 {
		maxChars = DefaultMaxChars
	}
	out := "## Ripple Local Memory\n"
	n := jsutil.Len(out)
	for _, f := range files {
		section := "\n### [" + string(f.Scope) + "] " + f.Name + "\n" + strings.TrimSpace(f.Content) + "\n"
		sl := jsutil.Len(section)
		if n+sl > maxChars {
			break
		}
		out += section
		n += sl
	}
	return out
}
