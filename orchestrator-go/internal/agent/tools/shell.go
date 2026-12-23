package tools

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"strings"
	"sync"
	"syscall"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
)

const (
	shellDefaultTimeout = 2 * time.Minute
	shellMaxTimeout     = 10 * time.Minute
	shellMaxOutput      = 30 << 10
)

// Shell runs a command in the workspace with a login shell.
type Shell struct{}

func (Shell) Kind() Kind { return KindExec }
func (Shell) Spec() llm.ToolSpec {
	return spec("shell", "Run a shell command in the workspace (login zsh/bash; non-interactive). Use for builds, tests, git and scripts. Output is combined stdout+stderr, truncated in the middle when long. Default timeout 120000 ms, max 600000.",
		`{"type":"object","properties":{"command":{"type":"string"},"timeout_ms":{"type":"integer"},"workdir":{"type":"string","description":"Directory relative to the workspace (default: workspace root)"}},"required":["command"]}`)
}

type lockedBuffer struct {
	mu sync.Mutex
	b  bytes.Buffer
}

func (l *lockedBuffer) Write(p []byte) (int, error) {
	l.mu.Lock()
	defer l.mu.Unlock()
	if l.b.Len() > 8<<20 { // hard cap: keep reading, stop storing
		return len(p), nil
	}
	return l.b.Write(p)
}

func shellPath() string {
	for _, s := range []string{os.Getenv("SHELL"), "/bin/zsh", "/bin/bash"} {
		if s != "" && (strings.HasSuffix(s, "zsh") || strings.HasSuffix(s, "bash")) {
			if _, err := os.Stat(s); err == nil {
				return s
			}
		}
	}
	return "/bin/sh"
}

func (Shell) Run(ctx context.Context, env *Env, args json.RawMessage) (string, error) {
	var a struct {
		Command   string `json:"command"`
		TimeoutMS int    `json:"timeout_ms"`
		Workdir   string `json:"workdir"`
	}
	if err := decode(args, &a); err != nil {
		return "", err
	}
	if strings.TrimSpace(a.Command) == "" {
		return "", errors.New("command is empty")
	}
	timeout := shellDefaultTimeout
	if a.TimeoutMS > 0 {
		timeout = min(time.Duration(a.TimeoutMS)*time.Millisecond, shellMaxTimeout)
	}
	ctx, cancel := context.WithTimeout(ctx, timeout)
	defer cancel()

	sh := shellPath()
	flag := "-c"
	if !strings.HasSuffix(sh, "/sh") {
		flag = "-lc" // login shell: user's PATH (nvm, brew, pyenv…)
	}
	cmd := exec.CommandContext(ctx, sh, flag, a.Command)
	cmd.Dir = resolve(env.Root, a.Workdir)
	cmd.Env = append(os.Environ(), "CI=1", "GIT_PAGER=cat", "PAGER=cat", "TERM=dumb", "NO_COLOR=1")
	cmd.Stdin = nil
	cmd.SysProcAttr = &syscall.SysProcAttr{Setpgid: true}
	cmd.Cancel = func() error { return syscall.Kill(-cmd.Process.Pid, syscall.SIGKILL) } // whole group
	cmd.WaitDelay = 2 * time.Second
	var out lockedBuffer
	cmd.Stdout, cmd.Stderr = &out, &out

	start := time.Now()
	err := cmd.Run()
	text := Truncate(strings.ToValidUTF8(out.b.String(), "�"), shellMaxOutput)
	var footer string
	switch {
	case errors.Is(ctx.Err(), context.DeadlineExceeded):
		footer = fmt.Sprintf("[timed out after %s; process group killed]", timeout)
	case err != nil:
		var ee *exec.ExitError
		if errors.As(err, &ee) {
			footer = fmt.Sprintf("[exit code %d, %s]", ee.ExitCode(), time.Since(start).Round(time.Millisecond))
		} else if !errors.Is(err, exec.ErrWaitDelay) {
			return "", err
		}
	default:
		footer = fmt.Sprintf("[exit code 0, %s]", time.Since(start).Round(time.Millisecond))
	}
	if strings.TrimSpace(text) == "" {
		text = "(no output)"
	}
	return strings.TrimRight(text, "\n") + "\n" + footer, nil
}
