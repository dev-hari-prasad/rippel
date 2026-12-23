// Package worktree manages isolated git worktrees (.ripple/worktrees/<thread-id>),
// dev-server port allocation (4100..4199) and shadow-git checkpoints that power
// one-click turn rollback without touching the user's commit history.
package worktree

import (
	"bytes"
	"context"
	"errors"
	"fmt"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
	"strings"
	"sync"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
)

// Info describes a created worktree.
type Info struct {
	ThreadID     string `json:"threadId"`
	RepoPath     string `json:"repoPath"`
	WorktreePath string `json:"worktreePath"`
	BranchName   string `json:"branchName"`
	DevPort      int    `json:"devPort"`
}

// Checkpoint is a shadow-git tree snapshot.
type Checkpoint struct {
	CheckpointID string `json:"checkpointId"`
	TreeHash     string `json:"treeHash"`
	CreatedAt    int64  `json:"createdAt"`
	Label        string `json:"label,omitempty"`
}

// Manager is safe for concurrent use.
type Manager struct {
	minPort, maxPort int

	mu          sync.Mutex
	ports       map[string]int
	checkpoints map[string][]Checkpoint
}

// New returns a manager using the inclusive port range [minPort, maxPort];
// zero values default to 4100..4199.
func New(minPort, maxPort int) *Manager {
	if minPort == 0 {
		minPort = 4100
	}
	if maxPort == 0 {
		maxPort = 4199
	}
	return &Manager{
		minPort:     minPort,
		maxPort:     maxPort,
		ports:       map[string]int{},
		checkpoints: map[string][]Checkpoint{},
	}
}

func runGit(ctx context.Context, cwd string, env []string, args ...string) (string, error) {
	cmd := exec.CommandContext(ctx, "git", args...)
	cmd.Dir = cwd
	if env != nil {
		cmd.Env = env
	}
	var stdout, stderr bytes.Buffer
	cmd.Stdout, cmd.Stderr = &stdout, &stderr
	if err := cmd.Run(); err != nil {
		return "", fmt.Errorf("git %s: %w: %s", strings.Join(args, " "), err, strings.TrimSpace(stderr.String()))
	}
	return strings.TrimSpace(stdout.String()), nil
}

func isPortFree(port int) bool {
	ln, err := net.Listen("tcp", net.JoinHostPort("127.0.0.1", strconv.Itoa(port)))
	if err != nil {
		return false
	}
	_ = ln.Close()
	return true
}

// AllocatePort returns the thread's port, reserving the first free one.
func (m *Manager) AllocatePort(threadID string) (int, error) {
	m.mu.Lock()
	defer m.mu.Unlock()
	if p, ok := m.ports[threadID]; ok {
		return p, nil
	}
	used := make(map[int]bool, len(m.ports))
	for _, p := range m.ports {
		used[p] = true
	}
	for port := m.minPort; port <= m.maxPort; port++ {
		if used[port] {
			continue
		}
		if isPortFree(port) {
			m.ports[threadID] = port
			return port, nil
		}
	}
	return 0, fmt.Errorf("No free dev ports available in range %d..%d", m.minPort, m.maxPort)
}

// ReleasePort frees the thread's reservation.
func (m *Manager) ReleasePort(threadID string) {
	m.mu.Lock()
	delete(m.ports, threadID)
	m.mu.Unlock()
}

// CreateWorktree creates (or reuses) <repo>/.ripple/worktrees/<thread-id> on
// branch ripple/<thread-id>.
func (m *Manager) CreateWorktree(ctx context.Context, repoPath, threadID string) (Info, error) {
	safe := jsutil.SafeID(threadID)
	root := filepath.Join(repoPath, ".ripple", "worktrees")
	info := Info{
		ThreadID:     threadID,
		RepoPath:     repoPath,
		WorktreePath: filepath.Join(root, safe),
		BranchName:   "ripple/" + safe,
	}
	port, err := m.AllocatePort(threadID)
	if err != nil {
		return Info{}, err
	}
	info.DevPort = port

	if err := os.MkdirAll(root, 0o755); err != nil {
		return Info{}, fmt.Errorf("create worktrees root: %w", err)
	}
	if _, err := os.Stat(info.WorktreePath); err == nil {
		return info, nil
	}
	if _, err := runGit(ctx, repoPath, nil, "worktree", "add", "-b", info.BranchName, info.WorktreePath); err != nil {
		// Branch might already exist; attach to it.
		if _, err2 := runGit(ctx, repoPath, nil, "worktree", "add", info.WorktreePath, info.BranchName); err2 != nil {
			return Info{}, err2
		}
	}
	return info, nil
}

// RemoveWorktree force-removes the thread's worktree and frees its port.
func (m *Manager) RemoveWorktree(ctx context.Context, repoPath, threadID string) {
	wt := filepath.Join(repoPath, ".ripple", "worktrees", jsutil.SafeID(threadID))
	m.ReleasePort(threadID)
	_, _ = runGit(ctx, repoPath, nil, "worktree", "remove", "--force", wt) // ignore if already removed
}

// CreateCheckpoint snapshots the working directory (including untracked files)
// into a git tree via a private shadow index, leaving the user's index alone.
func (m *Manager) CreateCheckpoint(ctx context.Context, worktreePath, threadID, label string) (Checkpoint, error) {
	gitDir, err := runGit(ctx, worktreePath, nil, "rev-parse", "--git-dir")
	if err != nil {
		return Checkpoint{}, err
	}
	if !filepath.IsAbs(gitDir) {
		gitDir = filepath.Join(worktreePath, gitDir)
	}
	shadowIndex := filepath.Join(gitDir, "ripple-shadow-"+jsutil.SafeID(threadID)+".index")
	env := append(os.Environ(), "GIT_INDEX_FILE="+shadowIndex)

	if _, err := runGit(ctx, worktreePath, env, "add", "-A"); err != nil {
		return Checkpoint{}, err
	}
	tree, err := runGit(ctx, worktreePath, env, "write-tree")
	if err != nil {
		return Checkpoint{}, err
	}
	now := jsutil.NowMillis()
	cp := Checkpoint{
		CheckpointID: "chk_" + strconv.FormatInt(now, 36) + "_" + tree[:min(7, len(tree))],
		TreeHash:     tree,
		CreatedAt:    now,
		Label:        label,
	}
	m.mu.Lock()
	m.checkpoints[threadID] = append(m.checkpoints[threadID], cp)
	m.mu.Unlock()
	return cp, nil
}

// ErrCheckpointNotFound is returned by RollbackToCheckpoint for unknown ids.
var ErrCheckpointNotFound = errors.New("checkpoint not found")

// RollbackToCheckpoint restores the working tree to the checkpoint tree and
// removes untracked files created since.
func (m *Manager) RollbackToCheckpoint(ctx context.Context, worktreePath, threadID, checkpointID string) (Checkpoint, error) {
	m.mu.Lock()
	var target *Checkpoint
	for _, c := range m.checkpoints[threadID] {
		if c.CheckpointID == checkpointID {
			c := c
			target = &c
			break
		}
	}
	m.mu.Unlock()
	if target == nil {
		return Checkpoint{}, fmt.Errorf("Checkpoint not found: %s: %w", checkpointID, ErrCheckpointNotFound)
	}
	if _, err := runGit(ctx, worktreePath, nil, "read-tree", "--reset", "-u", target.TreeHash); err != nil {
		return Checkpoint{}, err
	}
	if _, err := runGit(ctx, worktreePath, nil, "clean", "-fd"); err != nil {
		return Checkpoint{}, err
	}
	return *target, nil
}

// DiffSummary returns `git diff --stat` plus untracked files.
func (m *Manager) DiffSummary(ctx context.Context, worktreePath string) string {
	stat, err := runGit(ctx, worktreePath, nil, "diff", "--stat")
	if err != nil {
		return "Diff unavailable"
	}
	untracked, err := runGit(ctx, worktreePath, nil, "ls-files", "--others", "--exclude-standard")
	if err != nil {
		return "Diff unavailable"
	}
	var parts []string
	if stat != "" {
		parts = append(parts, stat)
	}
	if untracked != "" {
		parts = append(parts, "Untracked:\n"+untracked)
	}
	if len(parts) == 0 {
		return "No changes"
	}
	return strings.Join(parts, "\n")
}

// ListCheckpoints returns a copy of the thread's checkpoints.
func (m *Manager) ListCheckpoints(threadID string) []Checkpoint {
	m.mu.Lock()
	defer m.mu.Unlock()
	return append([]Checkpoint(nil), m.checkpoints[threadID]...)
}
