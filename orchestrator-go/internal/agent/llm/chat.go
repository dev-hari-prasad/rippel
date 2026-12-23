package llm

import (
	"context"
	"encoding/json"
	"net/http"
	"sort"
	"strconv"
	"strings"
)

// ChatClient speaks OpenAI-compatible Chat Completions
// (POST {BaseURL}/chat/completions) with streaming tool calls.
type ChatClient struct {
	BaseURL string
	Creds   Credentials
	Headers http.Header
	HTTP    *http.Client
}

func chatMessages(instructions string, msgs []Message) []any {
	out := []any{}
	if instructions != "" {
		out = append(out, map[string]any{"role": "system", "content": instructions})
	}
	for _, m := range msgs {
		switch m.Role {
		case RoleUser:
			out = append(out, map[string]any{"role": "user", "content": m.Text})
		case RoleAssistant:
			msg := map[string]any{"role": "assistant", "content": m.Text}
			if len(m.ToolCalls) > 0 {
				calls := make([]any, len(m.ToolCalls))
				for i, c := range m.ToolCalls {
					args := c.Arguments
					if args == "" {
						args = "{}"
					}
					calls[i] = map[string]any{"id": c.ID, "type": "function",
						"function": map[string]any{"name": c.Name, "arguments": args}}
				}
				msg["tool_calls"] = calls
				if m.Text == "" {
					msg["content"] = nil
				}
			}
			out = append(out, msg)
		case RoleTool:
			out = append(out, map[string]any{"role": "tool", "tool_call_id": m.ToolCallID, "content": m.Text})
		}
	}
	return out
}

// Stream implements Client.
func (c *ChatClient) Stream(ctx context.Context, req Request, onEvent func(Event)) (Result, error) {
	body := map[string]any{
		"model":          req.Model,
		"messages":       chatMessages(req.Instructions, req.Messages),
		"stream":         true,
		"stream_options": map[string]any{"include_usage": true},
	}
	if len(req.Tools) > 0 {
		tools := make([]any, len(req.Tools))
		for i, t := range req.Tools {
			tools[i] = map[string]any{"type": "function", "function": map[string]any{
				"name": t.Name, "description": t.Description, "parameters": t.Parameters}}
		}
		body["tools"] = tools
		body["tool_choice"] = "auto"
	}
	if req.ReasoningEffort != "" {
		body["reasoning_effort"] = req.ReasoningEffort
	}
	if req.Temperature != nil {
		body["temperature"] = *req.Temperature
	}
	if req.MaxOutputTokens > 0 {
		body["max_tokens"] = req.MaxOutputTokens
	}
	res, err := postJSON(ctx, c.HTTP, strings.TrimRight(c.BaseURL, "/")+"/chat/completions", c.Creds, c.Headers, body)
	if err != nil {
		return Result{}, err
	}
	defer res.Body.Close()

	type partial struct {
		id, name string
		args     strings.Builder
	}
	calls := map[int]*partial{}
	var (
		out      Result
		text     strings.Builder
		finished bool
	)
	out.Message.Role = RoleAssistant
	err = readSSE(res.Body, func(ev sseEvent) (bool, error) {
		var p struct {
			Choices []struct {
				Delta struct {
					Content          *string `json:"content"`
					ReasoningContent *string `json:"reasoning_content"`
					Reasoning        *string `json:"reasoning"`
					ToolCalls        []struct {
						Index    int    `json:"index"`
						ID       string `json:"id"`
						Function struct {
							Name      string `json:"name"`
							Arguments string `json:"arguments"`
						} `json:"function"`
					} `json:"tool_calls"`
				} `json:"delta"`
				FinishReason *string `json:"finish_reason"`
			} `json:"choices"`
			Usage *struct {
				PromptTokens     int `json:"prompt_tokens"`
				CompletionTokens int `json:"completion_tokens"`
				Details          struct {
					CachedTokens int `json:"cached_tokens"`
				} `json:"prompt_tokens_details"`
			} `json:"usage"`
			Error *struct {
				Code    any    `json:"code"`
				Message string `json:"message"`
			} `json:"error"`
		}
		if err := json.Unmarshal(ev.Data, &p); err != nil {
			return true, nil
		}
		if p.Error != nil {
			code, _ := p.Error.Code.(string)
			return false, &StreamError{Code: code, Message: p.Error.Message}
		}
		if p.Usage != nil {
			out.Usage = Usage{InputTokens: p.Usage.PromptTokens, OutputTokens: p.Usage.CompletionTokens, CachedTokens: p.Usage.Details.CachedTokens}
		}
		for _, ch := range p.Choices {
			d := ch.Delta
			if d.Content != nil && *d.Content != "" {
				text.WriteString(*d.Content)
				onEvent(Event{Kind: EventText, Delta: *d.Content})
			}
			for _, r := range []*string{d.ReasoningContent, d.Reasoning} {
				if r != nil && *r != "" {
					onEvent(Event{Kind: EventReasoning, Delta: *r})
				}
			}
			for _, tc := range d.ToolCalls {
				pc := calls[tc.Index]
				if pc == nil {
					pc = &partial{}
					calls[tc.Index] = pc
				}
				if tc.ID != "" {
					pc.id = tc.ID
				}
				if tc.Function.Name != "" {
					pc.name += tc.Function.Name
				}
				pc.args.WriteString(tc.Function.Arguments)
			}
			if ch.FinishReason != nil {
				finished = true
			}
		}
		return true, nil
	})
	if err != nil {
		return Result{}, err
	}
	if !finished && text.Len() == 0 && len(calls) == 0 {
		return Result{}, &StreamError{Message: "stream ended without a completion", Retryable: true}
	}
	idx := make([]int, 0, len(calls))
	for i := range calls {
		idx = append(idx, i)
	}
	sort.Ints(idx)
	for _, i := range idx {
		pc := calls[i]
		id := pc.id
		if id == "" {
			id = "call_" + strconv.Itoa(i)
		}
		out.Message.ToolCalls = append(out.Message.ToolCalls, ToolCall{ID: id, Name: pc.name, Arguments: pc.args.String()})
	}
	out.Message.Text = text.String()
	return out, nil
}
