package agent

import (
	"context"
	"fmt"
	"strings"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
)

const (
	compactAt        = 0.75 // fraction of the context window that triggers compaction
	pruneKeepRecent  = 0.30 // newest share of the window whose tool outputs stay intact
	prunedOutputHead = 600
)

// estimateTokens is a cheap chars/4 estimate (good enough for budgeting).
func estimateTokens(instructions string, msgs []llm.Message) int {
	n := len(instructions)
	for _, m := range msgs {
		n += len(m.Text) + 16
		for _, c := range m.ToolCalls {
			n += len(c.Name) + len(c.Arguments) + 16
		}
		for _, r := range m.Reasoning {
			n += len(r) / 2 // encrypted reasoning is base64; count it lightly
		}
	}
	return n / 4
}

// prune shortens old tool outputs and drops old reasoning items, keeping the
// newest part of the transcript intact. It never removes messages.
func prune(msgs []llm.Message, keepTokens int) ([]llm.Message, bool) {
	out := make([]llm.Message, len(msgs))
	copy(out, msgs)
	changed := false
	recent := 0
	for i := len(out) - 1; i >= 0; i-- {
		recent += estimateTokens("", out[i:i+1])
		if recent <= keepTokens {
			continue
		}
		m := out[i]
		if m.Role == llm.RoleTool && len(m.Text) > prunedOutputHead*2 {
			m.Text = m.Text[:prunedOutputHead] + fmt.Sprintf("\n…[older tool output pruned: %d bytes]", len(m.Text)-prunedOutputHead)
			changed = true
		}
		if m.Role == llm.RoleAssistant && len(m.Reasoning) > 0 {
			m.Reasoning = nil
			changed = true
		}
		out[i] = m
	}
	return out, changed
}

const summaryPrompt = `You are compacting an agent's working session so it can continue in a fresh context.
Write a dense handoff summary of the conversation so far for the same agent to continue from. Include:
- The user's goals and every explicit instruction or constraint, quoting key wording.
- What was done: files changed (paths), commands run and their outcomes, pages visited.
- Current state: what works, what is failing (exact errors), open questions.
- The next steps that were planned.
Be specific and terse; omit pleasantries. Do not call tools.`

// maybeCompact keeps the transcript within the model's context window:
// first by pruning old tool output, then by summarizing older turns.
func (a *Agent) maybeCompact(ctx context.Context, c llm.Client, info ModelInfo, instructions, threadID string, msgs []llm.Message, out *streamer) ([]llm.Message, error) {
	limit := int(float64(info.ContextWindow) * compactAt)
	if estimateTokens(instructions, msgs) <= limit {
		return msgs, nil
	}
	if pruned, changed := prune(msgs, int(float64(info.ContextWindow)*pruneKeepRecent)); changed {
		msgs = pruned
		if estimateTokens(instructions, msgs) <= limit {
			return msgs, a.o.Sessions.Replace(threadID, msgs)
		}
	}
	// Summarize everything before the latest user message.
	split := -1
	for i := len(msgs) - 1; i >= 0; i-- {
		if msgs[i].Role == llm.RoleUser {
			split = i
			break
		}
	}
	if split <= 0 {
		return msgs, nil // a single huge turn: nothing older to fold
	}
	out.note("Compacting conversation to stay within the model's context window…")
	head := append(append([]llm.Message{}, msgs[:split]...), llm.Message{Role: llm.RoleUser,
		Text: "Summarize the conversation above as instructed."})
	res, err := a.stream(ctx, c, llm.Request{Model: info.Model, Instructions: summaryPrompt, Messages: head}, newStreamer(func(types.AgentEvent) {}))
	if err != nil {
		return nil, fmt.Errorf("compaction failed: %w", err)
	}
	summary := strings.TrimSpace(res.Message.Text)
	compacted := append([]llm.Message{{Role: llm.RoleUser,
		Text: "[Earlier conversation, summarized after compaction]\n\n" + summary}}, msgs[split:]...)
	return compacted, a.o.Sessions.Replace(threadID, compacted)
}
