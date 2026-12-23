package worktree

import (
	"context"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
)

func git(t *testing.T, dir string, args ...string) {
	t.Helper()
	cmd := exec.Command("git", args...)
	cmd.Dir = dir
	if out, err := cmd.CombinedOutput(); err != nil {
		t.Fatalf("git %v: %v\n%s", args, err, out)
	}
}

func initRepo(t *testing.T) string {
	t.Helper()
	dir := t.TempDir()
	git(t, dir, "init", "-q")
	git(t, dir, "config", "user.email", "test@ripple.local")
	git(t, dir, "config", "user.name", "Ripple Test")
	if err := os.WriteFile(filepath.Join(dir, "app.txt"), []byte("v1-clean\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	git(t, dir, "add", ".")
	git(t, dir, "commit", "-q", "-m", "init")
	return dir
}

// Port of rpc-and-worktree.test.ts "creates shadow-git checkpoints…".
func TestCheckpointAndRollback(t *testing.T) {
	ctx := context.Background()
	repo := initRepo(t)
	target := filepath.Join(repo, "app.txt")

	m := New(4150, 4160)
	port, err := m.AllocatePort("thr_1")
	if err != nil {
		t.Fatal(err)
	}
	if port < 4150 || port > 4160 {
		t.Fatalf("port %d out of range", port)
	}
	if again, _ := m.AllocatePort("thr_1"); again != port {
		t.Fatalf("allocation not sticky: %d vs %d", again, port)
	}

	chk, err := m.CreateCheckpoint(ctx, repo, "thr_1", "before-edit")
	if err != nil {
		t.Fatal(err)
	}
	_ = os.WriteFile(target, []byte("v2-broken\n"), 0o644)
	_ = os.WriteFile(filepath.Join(repo, "extra.tmp"), []byte("junk"), 0o644)

	if _, err := m.RollbackToCheckpoint(ctx, repo, "thr_1", chk.CheckpointID); err != nil {
		t.Fatal(err)
	}
	got, _ := os.ReadFile(target)
	if string(got) != "v1-clean\n" {
		t.Fatalf("restored = %q", got)
	}
	if _, err := os.Stat(filepath.Join(repo, "extra.tmp")); !os.IsNotExist(err) {
		t.Fatalf("extra.tmp should be removed, stat err = %v", err)
	}
	if _, err := m.RollbackToCheckpoint(ctx, repo, "thr_1", "chk_missing"); err == nil {
		t.Fatal("expected error for unknown checkpoint")
	}
}

func TestCreateWorktreeAndDiffSummary(t *testing.T) {
	ctx := context.Background()
	repo := initRepo(t)
	m := New(4170, 4179)
	info, err := m.CreateWorktree(ctx, repo, "thr/odd id")
	if err != nil {
		t.Fatal(err)
	}
	if want := filepath.Join(repo, ".ripple", "worktrees", "thr_odd_id"); info.WorktreePath != want {
		t.Fatalf("worktree path %q, want %q", info.WorktreePath, want)
	}
	if info.BranchName != "ripple/thr_odd_id" {
		t.Fatalf("branch %q", info.BranchName)
	}
	if s := m.DiffSummary(ctx, info.WorktreePath); s != "No changes" {
		t.Fatalf("diff summary %q", s)
	}
	_ = os.WriteFile(filepath.Join(info.WorktreePath, "new.txt"), []byte("x"), 0o644)
	if s := m.DiffSummary(ctx, info.WorktreePath); s != "Untracked:\nnew.txt" {
		t.Fatalf("diff summary %q", s)
	}
	// Reuse is idempotent.
	if again, err := m.CreateWorktree(ctx, repo, "thr/odd id"); err != nil || again.DevPort != info.DevPort {
		t.Fatalf("reuse: %v %+v", err, again)
	}
	m.RemoveWorktree(ctx, repo, "thr/odd id")
}
