package llm

import (
	"context"
	"encoding/json"
	"net/http"
	"strings"
)

// ResponsesClient speaks the OpenAI Responses API (POST {BaseURL}/responses).
// It always sends store:false and replays reasoning items with
// encrypted_content, which is what Sign in with ChatGPT plan usage requires
// (no server-side state, no previous_response_id, no system-role messages).
type ResponsesClient struct {
	BaseURL string // e.g. https://api.openai.com/v1
	Creds   Credentials
	Headers http.Header
	HTTP    *http.Client
	// OmitUnsupported drops fields the ChatGPT plan rejects (it already sends
	// none of them; kept as an explicit switch for future fields).
	OmitUnsupported bool
}

func responsesInput(msgs []Message) []any {
	var out []any
	for _, m := range msgs {
		switch m.Role {
		case RoleUser:
			out = append(out, map[string]any{"type": "message", "role": "user",
				"content": []any{map[string]any{"type": "input_text", "text": m.Text}}})
		case RoleAssistant:
			for _, r := range m.Reasoning {
				out = append(out, r)
			}
			if m.Text != "" {
				out = append(out, map[string]any{"type": "message", "role": "assistant",
					"content": []any{map[string]any{"type": "output_text", "text": m.Text}}})
			}
			for _, c := range m.ToolCalls {
				out = append(out, map[string]any{"type": "function_call", "call_id": c.ID, "name": c.Name, "arguments": c.Arguments})
			}
		case RoleTool:
			out = append(out, map[string]any{"type": "function_call_output", "call_id": m.ToolCallID, "output": m.Text})
		}
	}
	return out
}

// Stream implements Client.
func (c *ResponsesClient) Stream(ctx context.Context, req Request, onEvent func(Event)) (Result, error) {
	tools := make([]any, 0, len(req.Tools))
	for _, t := range req.Tools {
		tools = append(tools, map[string]any{"type": "function", "name": t.Name, "description": t.Description,
			"parameters": t.Parameters, "strict": false})
	}
	body := map[string]any{
		"model":               req.Model,
		"instructions":        req.Instructions,
		"input":               responsesInput(req.Messages),
		"stream":              true,
		"store":               false,
		"parallel_tool_calls": true,
		"include":             []string{"reasoning.encrypted_content"},
	}
	if len(tools) > 0 {
		body["tools"] = tools
		body["tool_choice"] = "auto"
	}
	if req.ReasoningEffort != "" {
		body["reasoning"] = map[string]any{"effort": req.ReasoningEffort, "summary": "auto"}
	}
	if !c.OmitUnsupported {
		if req.Temperature != nil {
			body["temperature"] = *req.Temperature
		}
		if req.MaxOutputTokens > 0 {
			body["max_output_tokens"] = req.MaxOutputTokens
		}
	}
	res, err := postJSON(ctx, c.HTTP, strings.TrimRight(c.BaseURL, "/")+"/responses", c.Creds, c.Headers, body)
	if err != nil {
		return Result{}, err
	}
	defer res.Body.Close()

	var (
		out       Result
		textDelta strings.Builder
		finalText []string
		done      bool
	)
	out.Message.Role = RoleAssistant
	err = readSSE(res.Body, func(ev sseEvent) (bool, error) {
		var p struct {
			Type     string          `json:"type"`
			Delta    string          `json:"delta"`
			Item     json.RawMessage `json:"item"`
			Code     string          `json:"code"`
			Message  string          `json:"message"`
			Response struct {
				Usage *struct {
					InputTokens  int `json:"input_tokens"`
					OutputTokens int `json:"output_tokens"`
					InputDetails struct {
						CachedTokens int `json:"cached_tokens"`
					} `json:"input_tokens_details"`
				} `json:"usage"`
				Error *struct {
					Code    string `json:"code"`
					Message string `json:"message"`
				} `json:"error"`
				IncompleteDetails *struct {
					Reason string `json:"reason"`
				} `json:"incomplete_details"`
			} `json:"response"`
		}
		if err := json.Unmarshal(ev.Data, &p); err != nil {
			return true, nil // tolerate unknown/keepalive payloads
		}
		typ := p.Type
		if typ == "" {
			typ = ev.Event
		}
		switch typ {
		case "response.output_text.delta":
			textDelta.WriteString(p.Delta)
			onEvent(Event{Kind: EventText, Delta: p.Delta})
		case "response.reasoning_summary_text.delta", "response.reasoning_text.delta":
			onEvent(Event{Kind: EventReasoning, Delta: p.Delta})
		case "response.reasoning_summary_part.done":
			onEvent(Event{Kind: EventReasoning, Delta: "\n\n"})
		case "response.output_item.done":
			var item struct {
				Type      string `json:"type"`
				CallID    string `json:"call_id"`
				Name      string `json:"name"`
				Arguments string `json:"arguments"`
				Content   []struct {
					Type string `json:"type"`
					Text string `json:"text"`
				} `json:"content"`
			}
			if json.Unmarshal(p.Item, &item) != nil {
				return true, nil
			}
			switch item.Type {
			case "function_call":
				out.Message.ToolCalls = append(out.Message.ToolCalls, ToolCall{ID: item.CallID, Name: item.Name, Arguments: item.Arguments})
			case "reasoning":
				out.Message.Reasoning = append(out.Message.Reasoning, append(json.RawMessage(nil), p.Item...))
			case "message":
				for _, c := range item.Content {
					if c.Type == "output_text" {
						finalText = append(finalText, c.Text)
					}
				}
			}
		case "response.completed":
			if u := p.Response.Usage; u != nil {
				out.Usage = Usage{InputTokens: u.InputTokens, OutputTokens: u.OutputTokens, CachedTokens: u.InputDetails.CachedTokens}
			}
			done = true
			return false, nil
		case "response.incomplete":
			reason := "unknown"
			if p.Response.IncompleteDetails != nil {
				reason = p.Response.IncompleteDetails.Reason
			}
			return false, &StreamError{Code: "incomplete", Message: "response incomplete: " + reason}
		case "response.failed":
			e := &StreamError{Message: "response failed"}
			if p.Response.Error != nil {
				e.Code, e.Message = p.Response.Error.Code, p.Response.Error.Message
			}
			e.Retryable = e.Code == "server_error" || e.Code == "rate_limit_exceeded"
			return false, e
		case "error":
			return false, &StreamError{Code: p.Code, Message: p.Message,
				Retryable: p.Code == "server_error" || p.Code == "rate_limit_exceeded"}
		}
		return true, nil
	})
	if err != nil {
		return Result{}, err
	}
	if !done {
		return Result{}, &StreamError{Message: "stream ended before response.completed", Retryable: true}
	}
	if len(finalText) > 0 {
		out.Message.Text = strings.Join(finalText, "")
	} else {
		out.Message.Text = textDelta.String()
	}
	return out, nil
}
