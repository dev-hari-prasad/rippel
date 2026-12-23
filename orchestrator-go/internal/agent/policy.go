package agent

import (
	"strings"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/tools"
)

// ApprovalMode controls when the user is asked before a tool runs. Edits
// are covered by the pre-turn checkpoint (one-click rollback), so the
// default asks only for shell commands that are not plainly read-only.
type ApprovalMode string

const (
	ApprovalAuto     ApprovalMode = "auto"      // never ask
	ApprovalAskExec  ApprovalMode = "ask-exec"  // ask for non-trivial shell commands (default)
	ApprovalAskAll   ApprovalMode = "ask-all"   // ask for writes, shell and browser actions
	ApprovalReadOnly ApprovalMode = "read-only" // deny writes, shell and browser actions
)

// ParseApprovalMode maps a config/env value, defaulting to ask-exec.
func ParseApprovalMode(s string) ApprovalMode {
	switch m := ApprovalMode(strings.ToLower(strings.TrimSpace(s))); m {
	case ApprovalAuto, ApprovalAskExec, ApprovalAskAll, ApprovalReadOnly:
		return m
	}
	return ApprovalAskExec
}

// requires reports whether a call needs approval, or must be denied outright.
func (m ApprovalMode) requires(k tools.Kind, _ string, input map[string]any) (need, deny bool) {
	if k == tools.KindRead {
		return false, false
	}
	switch m {
	case ApprovalAuto:
		return false, false
	case ApprovalReadOnly:
		if k == tools.KindExec {
			cmd, _ := input["command"].(string)
			return false, !SafeCommand(cmd)
		}
		return false, true
	case ApprovalAskAll:
		return true, false
	default:
		if k == tools.KindExec {
			cmd, _ := input["command"].(string)
			return !SafeCommand(cmd), false
		}
		return false, false
	}
}

var safeHeads = map[string]bool{
	"ls": true, "pwd": true, "cat": true, "head": true, "tail": true, "wc": true, "rg": true, "grep": true,
	"echo": true, "which": true, "tree": true, "file": true, "stat": true, "du": true, "df": true, "date": true,
	"sort": true, "uniq": true, "cut": true, "diff": true, "basename": true, "dirname": true, "realpath": true,
	"find": true, "jq": true, "true": true, "uname": true, "whoami": true, "nl": true,
}

var safeSub = map[string]map[string]bool{
	"git": {"status": true, "diff": true, "log": true, "show": true, "branch": true, "rev-parse": true, "ls-files": true, "blame": true, "remote": true, "describe": true, "shortlog": true},
	// Builds and tests run repository code, so they are deliberately absent:
	// approve them once with "always" to let the agent iterate freely.
	"go":    {"vet": true, "list": true, "version": true, "env": true, "doc": true},
	"npm":   {"ls": true, "view": true, "outdated": true},
	"cargo": {"tree": true},
	"node":  {"--version": true, "-v": true},
}

var listFlags = map[string]bool{"-a": true, "-v": true, "-vv": true, "-r": true, "--list": true, "--show-current": true, "--all": true}

// SafeCommand reports whether cmd is a plainly read-only/build command:
// every pipeline segment starts with an allow-listed program, and there is
// no redirection, substitution or command chaining beyond pipes and &&.
func SafeCommand(cmd string) bool {
	cmd = strings.TrimSpace(cmd)
	if cmd == "" || strings.ContainsAny(cmd, "><`;\n") || strings.Contains(cmd, "$(") || strings.Contains(cmd, "||") {
		return false
	}
	for _, chain := range strings.Split(cmd, "&&") {
		for _, seg := range strings.Split(chain, "|") {
			f := strings.Fields(seg)
			if len(f) == 0 {
				return false
			}
			if strings.Contains(f[0], "=") { // VAR=x cmd
				return false
			}
			head := f[0]
			if subs, ok := safeSub[head]; ok {
				if len(f) < 2 || !subs[f[1]] {
					return false
				}
				if head == "git" && (f[1] == "branch" || f[1] == "remote") {
					for _, a := range f[2:] { // listing only, never -D/add/remove
						if !listFlags[a] {
							return false
						}
					}
				}
				continue
			}
			if !safeHeads[head] {
				return false
			}
			if head == "find" {
				for _, a := range f[1:] {
					if a == "-exec" || a == "-execdir" || a == "-delete" || a == "-ok" || a == "-fprint" {
						return false
					}
				}
			}
		}
	}
	return true
}
