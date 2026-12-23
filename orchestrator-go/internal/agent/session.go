package agent

import (
	"bufio"
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"sync"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
)

// Sessions persists each thread's model transcript (separate from the UI
// event log) so later turns continue the same conversation.
// Layout: <dir>/<thread>.jsonl, one llm.Message per line, 0600.
type Sessions struct {
	dir string
	mu  sync.Mutex
}

// NewSessions stores transcripts under dir.
func NewSessions(dir string) *Sessions { return &Sessions{dir: dir} }

func (s *Sessions) path(threadID string) string {
	return filepath.Join(s.dir, jsutil.SafeID(threadID)+".jsonl")
}

func (s *Sessions) todosPath(threadID string) string {
	return filepath.Join(s.dir, jsutil.SafeID(threadID)+".todos.json")
}

// SaveTodos persists the thread's current plan items.
func (s *Sessions) SaveTodos(threadID string, items []types.TodoItem) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := os.MkdirAll(s.dir, 0o700); err != nil {
		return err
	}
	raw, err := json.Marshal(items)
	if err != nil {
		return err
	}
	return os.WriteFile(s.todosPath(threadID), raw, 0o600)
}

// LoadTodos returns the thread's saved plan items, if any.
func (s *Sessions) LoadTodos(threadID string) ([]types.TodoItem, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	raw, err := os.ReadFile(s.todosPath(threadID))
	if errors.Is(err, os.ErrNotExist) {
		return nil, nil
	}
	if err != nil {
		return nil, err
	}
	var out []types.TodoItem
	if err := json.Unmarshal(raw, &out); err != nil {
		return nil, err
	}
	return out, nil
}

// Load returns the transcript (empty when none).
func (s *Sessions) Load(threadID string) ([]llm.Message, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	f, err := os.Open(s.path(threadID))
	if errors.Is(err, os.ErrNotExist) {
		return nil, nil
	}
	if err != nil {
		return nil, err
	}
	defer f.Close()
	var out []llm.Message
	sc := bufio.NewScanner(f)
	sc.Buffer(make([]byte, 0, 64<<10), 64<<20)
	for sc.Scan() {
		var m llm.Message
		if json.Unmarshal(sc.Bytes(), &m) == nil {
			out = append(out, m)
		}
	}
	return repair(out), sc.Err()
}

// Append adds messages.
func (s *Sessions) Append(threadID string, msgs ...llm.Message) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := os.MkdirAll(s.dir, 0o700); err != nil {
		return err
	}
	f, err := os.OpenFile(s.path(threadID), os.O_CREATE|os.O_APPEND|os.O_WRONLY, 0o600)
	if err != nil {
		return err
	}
	defer f.Close()
	return writeLines(f, msgs)
}

// Replace atomically rewrites the transcript (after compaction).
func (s *Sessions) Replace(threadID string, msgs []llm.Message) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := os.MkdirAll(s.dir, 0o700); err != nil {
		return err
	}
	tmp, err := os.CreateTemp(s.dir, ".session-*")
	if err != nil {
		return err
	}
	defer os.Remove(tmp.Name())
	if err := writeLines(tmp, msgs); err != nil {
		tmp.Close()
		return err
	}
	if err := tmp.Chmod(0o600); err != nil {
		tmp.Close()
		return err
	}
	if err := tmp.Close(); err != nil {
		return err
	}
	return os.Rename(tmp.Name(), s.path(threadID))
}

func writeLines(f *os.File, msgs []llm.Message) error {
	w := bufio.NewWriter(f)
	for _, m := range msgs {
		b, err := json.Marshal(m)
		if err != nil {
			return err
		}
		w.Write(b)
		w.WriteByte('\n')
	}
	return w.Flush()
}

// repair makes a transcript valid for the APIs: every assistant tool call
// gets a result (a crash or cancel mid-tool leaves dangling calls).
func repair(msgs []llm.Message) []llm.Message {
	out := make([]llm.Message, 0, len(msgs))
	for i := 0; i < len(msgs); i++ {
		m := msgs[i]
		out = append(out, m)
		if m.Role != llm.RoleAssistant || len(m.ToolCalls) == 0 {
			continue
		}
		answered := map[string]bool{}
		j := i + 1
		for ; j < len(msgs) && msgs[j].Role == llm.RoleTool; j++ {
			answered[msgs[j].ToolCallID] = true
			out = append(out, msgs[j])
		}
		for _, c := range m.ToolCalls {
			if !answered[c.ID] {
				out = append(out, llm.Message{Role: llm.RoleTool, ToolCallID: c.ID, Text: "[aborted: the turn was interrupted before this tool finished]"})
			}
		}
		i = j - 1
	}
	return out
}
