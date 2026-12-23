// Package threads implements the append-only JSONL tree store for agent
// threads (~/.ripple/threads/<id>.jsonl + index.json). Every event links to its
// parent via parentId so branches and rollbacks preserve full history.
package threads

import (
	"bufio"
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	"sort"
	"sync"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
)

// ErrNotFound is returned when a thread id is unknown.
var ErrNotFound = errors.New("thread not found")

// Store is safe for concurrent use.
type Store struct {
	baseDir    string
	threadsDir string
	indexPath  string

	mu          sync.Mutex
	initialized bool
	threads     map[string]*types.ThreadMetadata
	order       []string // insertion order, for stable sorting ties
}

// New creates a store rooted at baseDir (default ~/.ripple).
func New(baseDir string) *Store {
	if baseDir == "" {
		home, _ := os.UserHomeDir()
		baseDir = filepath.Join(home, ".ripple")
	}
	threadsDir := filepath.Join(baseDir, "threads")
	return &Store{
		baseDir:    baseDir,
		threadsDir: threadsDir,
		indexPath:  filepath.Join(threadsDir, "index.json"),
		threads:    map[string]*types.ThreadMetadata{},
	}
}

// Init loads index.json. It is idempotent.
func (s *Store) Init() error {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.initLocked()
}

func (s *Store) initLocked() error {
	if s.initialized {
		return nil
	}
	if err := os.MkdirAll(s.threadsDir, 0o755); err != nil {
		return fmt.Errorf("create threads dir: %w", err)
	}
	raw, err := os.ReadFile(s.indexPath)
	switch {
	case errors.Is(err, fs.ErrNotExist):
	case err != nil:
		return fmt.Errorf("read thread index: %w", err)
	default:
		var items []types.ThreadMetadata
		if err := json.Unmarshal(raw, &items); err != nil {
			return fmt.Errorf("parse thread index: %w", err)
		}
		for i := range items {
			item := items[i]
			s.put(&item)
		}
	}
	s.initialized = true
	return nil
}

func (s *Store) put(m *types.ThreadMetadata) {
	if _, ok := s.threads[m.ThreadID]; !ok {
		s.order = append(s.order, m.ThreadID)
	}
	s.threads[m.ThreadID] = m
}

func (s *Store) threadFile(threadID string) string {
	return filepath.Join(s.threadsDir, jsutil.SafeID(threadID)+".jsonl")
}

// sortedLocked returns copies sorted by updatedAt desc (stable on insertion order).
func (s *Store) sortedLocked() []types.ThreadMetadata {
	out := make([]types.ThreadMetadata, 0, len(s.order))
	for _, id := range s.order {
		out = append(out, *s.threads[id])
	}
	sort.SliceStable(out, func(i, j int) bool { return out[i].UpdatedAt > out[j].UpdatedAt })
	return out
}

func (s *Store) saveIndexLocked() error {
	data, err := jsutil.MarshalIndent(s.sortedLocked())
	if err != nil {
		return err
	}
	if err := os.WriteFile(s.indexPath, data, 0o644); err != nil {
		return fmt.Errorf("write thread index: %w", err)
	}
	return nil
}

// CreateParams are the inputs of CreateThread.
type CreateParams struct {
	Title        string
	RepoPath     string
	Provider     types.ProviderID
	Model        string
	ContainerID  string
	WorktreePath string
	DevPort      int
	ThreadID     string
}

// CreateThread registers a new thread and creates its empty JSONL file.
func (s *Store) CreateThread(p CreateParams) (types.ThreadMetadata, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := s.initLocked(); err != nil {
		return types.ThreadMetadata{}, err
	}
	now := jsutil.NowMillis()
	id := p.ThreadID
	if id == "" {
		id = jsutil.ShortID("thr_", 8)
	}
	container := p.ContainerID
	if container == "" {
		container = "ripple-" + id
	}
	m := &types.ThreadMetadata{
		ThreadID:     id,
		Title:        p.Title,
		RepoPath:     p.RepoPath,
		WorktreePath: p.WorktreePath,
		DevPort:      p.DevPort,
		ContainerID:  container,
		Provider:     p.Provider,
		Model:        p.Model,
		CreatedAt:    now,
		UpdatedAt:    now,
	}
	s.put(m)
	if err := s.saveIndexLocked(); err != nil {
		return types.ThreadMetadata{}, err
	}
	f, err := os.OpenFile(s.threadFile(id), os.O_CREATE|os.O_APPEND|os.O_WRONLY, 0o644)
	if err != nil {
		return types.ThreadMetadata{}, fmt.Errorf("create thread file: %w", err)
	}
	if err := f.Close(); err != nil {
		return types.ThreadMetadata{}, err
	}
	return *m, nil
}

// Patch lists the mutable thread fields; nil means "leave unchanged".
type Patch struct {
	Title        *string
	RepoPath     *string
	WorktreePath *string
	DevPort      *int
	ContainerID  *string
	Provider     *types.ProviderID
	Model        *string
}

// UpdateThread applies patch and bumps updatedAt.
func (s *Store) UpdateThread(threadID string, p Patch) (types.ThreadMetadata, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := s.initLocked(); err != nil {
		return types.ThreadMetadata{}, err
	}
	existing, ok := s.threads[threadID]
	if !ok {
		return types.ThreadMetadata{}, fmt.Errorf("Thread not found: %s: %w", threadID, ErrNotFound)
	}
	u := *existing
	if p.Title != nil {
		u.Title = *p.Title
	}
	if p.RepoPath != nil {
		u.RepoPath = *p.RepoPath
	}
	if p.WorktreePath != nil {
		u.WorktreePath = *p.WorktreePath
	}
	if p.DevPort != nil {
		u.DevPort = *p.DevPort
	}
	if p.ContainerID != nil {
		u.ContainerID = *p.ContainerID
	}
	if p.Provider != nil {
		u.Provider = *p.Provider
	}
	if p.Model != nil {
		u.Model = *p.Model
	}
	u.UpdatedAt = jsutil.NowMillis()
	s.threads[threadID] = &u
	if err := s.saveIndexLocked(); err != nil {
		return types.ThreadMetadata{}, err
	}
	return u, nil
}

// GetThread returns the thread metadata and whether it exists.
func (s *Store) GetThread(threadID string) (types.ThreadMetadata, bool, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := s.initLocked(); err != nil {
		return types.ThreadMetadata{}, false, err
	}
	m, ok := s.threads[threadID]
	if !ok {
		return types.ThreadMetadata{}, false, nil
	}
	return *m, true, nil
}

// ListThreads returns all threads, most recently updated first.
func (s *Store) ListThreads() ([]types.ThreadMetadata, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := s.initLocked(); err != nil {
		return nil, err
	}
	return s.sortedLocked(), nil
}

// AppendEvent assigns id/timestamp when missing and appends one JSONL line.
func (s *Store) AppendEvent(evt types.AgentEvent) (types.AgentEvent, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := s.initLocked(); err != nil {
		return types.AgentEvent{}, err
	}
	if evt.ID == "" {
		evt.ID = jsutil.ShortID("evt_", 12)
	}
	if evt.Timestamp == 0 {
		evt.Timestamp = jsutil.NowMillis()
	}
	line, err := jsutil.Marshal(evt)
	if err != nil {
		return types.AgentEvent{}, fmt.Errorf("encode event: %w", err)
	}
	f, err := os.OpenFile(s.threadFile(evt.ThreadID), os.O_CREATE|os.O_APPEND|os.O_WRONLY, 0o644)
	if err != nil {
		return types.AgentEvent{}, fmt.Errorf("open thread file: %w", err)
	}
	_, werr := f.Write(append(line, '\n'))
	cerr := f.Close()
	if err := errors.Join(werr, cerr); err != nil {
		return types.AgentEvent{}, fmt.Errorf("append event: %w", err)
	}
	if t, ok := s.threads[evt.ThreadID]; ok {
		t.UpdatedAt = evt.Timestamp
		if err := s.saveIndexLocked(); err != nil {
			return types.AgentEvent{}, err
		}
	}
	return evt, nil
}

// GetEvents reads every event of a thread in append order.
func (s *Store) GetEvents(threadID string) ([]types.AgentEvent, error) {
	s.mu.Lock()
	if err := s.initLocked(); err != nil {
		s.mu.Unlock()
		return nil, err
	}
	path := s.threadFile(threadID)
	s.mu.Unlock()

	raw, err := os.ReadFile(path)
	if errors.Is(err, fs.ErrNotExist) {
		return []types.AgentEvent{}, nil
	}
	if err != nil {
		return nil, fmt.Errorf("read thread file: %w", err)
	}
	events := []types.AgentEvent{}
	sc := bufio.NewScanner(bytes.NewReader(raw))
	sc.Buffer(make([]byte, 0, 64*1024), 64*1024*1024)
	for sc.Scan() {
		line := bytes.TrimSpace(sc.Bytes())
		if len(line) == 0 {
			continue
		}
		var e types.AgentEvent
		if err := json.Unmarshal(line, &e); err != nil {
			return nil, fmt.Errorf("parse event in %s: %w", path, err)
		}
		events = append(events, e)
	}
	return events, sc.Err()
}

// GetBranchPath reconstructs the root→leaf path via parentId links.
func (s *Store) GetBranchPath(threadID, leafEventID string) ([]types.AgentEvent, error) {
	events, err := s.GetEvents(threadID)
	if err != nil {
		return nil, err
	}
	byID := make(map[string]types.AgentEvent, len(events))
	for _, e := range events {
		byID[e.ID] = e
	}
	var path []types.AgentEvent
	seen := map[string]bool{}
	cur, ok := byID[leafEventID]
	for ok && !seen[cur.ID] {
		seen[cur.ID] = true
		path = append(path, cur)
		if cur.ParentID == nil {
			break
		}
		cur, ok = byID[*cur.ParentID]
	}
	for i, j := 0, len(path)-1; i < j; i, j = i+1, j-1 {
		path[i], path[j] = path[j], path[i]
	}
	return path, nil
}
