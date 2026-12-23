package llm

import (
	"context"
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
	"time"
)

func sseServer(t *testing.T, path string, frames []string, check func(body map[string]any, r *http.Request)) *httptest.Server {
	t.Helper()
	return httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.URL.Path != path {
			http.Error(w, "bad path "+r.URL.Path, 404)
			return
		}
		raw, _ := io.ReadAll(r.Body)
		var body map[string]any
		_ = json.Unmarshal(raw, &body)
		if check != nil {
			check(body, r)
		}
		w.Header().Set("Content-Type", "text/event-stream")
		for _, f := range frames {
			_, _ = io.WriteString(w, f+"\n\n")
		}
	}))
}

var transcript = []Message{
	{Role: RoleUser, Text: "fix the bug"},
	{Role: RoleAssistant, Text: "Looking.", Reasoning: []json.RawMessage{json.RawMessage(`{"type":"reasoning","id":"rs_1","encrypted_content":"opaque"}`)},
		ToolCalls: []ToolCall{{ID: "call_1", Name: "read", Arguments: `{"path":"a.go"}`}}},
	{Role: RoleTool, ToolCallID: "call_1", Text: "package a"},
}

func TestResponsesStreamAndWireFormat(t *testing.T) {
	frames := []string{
		`event: response.created` + "\n" + `data: {"type":"response.created"}`,
		`data: {"type":"response.reasoning_summary_text.delta","delta":"thinking"}`,
		`data: {"type":"response.output_text.delta","delta":"Hel"}`,
		`data: {"type":"response.output_text.delta","delta":"lo"}`,
		`data: {"type":"response.output_item.done","item":{"type":"reasoning","id":"rs_2","encrypted_content":"enc2"}}`,
		`data: {"type":"response.output_item.done","item":{"type":"message","content":[{"type":"output_text","text":"Hello"}]}}`,
		`data: {"type":"response.output_item.done","item":{"type":"function_call","call_id":"call_9","name":"shell","arguments":"{\"command\":\"ls\"}"}}`,
		`data: {"type":"response.completed","response":{"usage":{"input_tokens":120,"output_tokens":30,"input_tokens_details":{"cached_tokens":100}}}}`,
	}
	srv := sseServer(t, "/v1/responses", frames, func(body map[string]any, r *http.Request) {
		if r.Header.Get("Authorization") != "Bearer k" || body["store"] != false || body["stream"] != true {
			t.Errorf("headers/body: %v %v", r.Header, body)
		}
		for _, banned := range []string{"temperature", "top_p", "max_output_tokens", "previous_response_id", "metadata", "user"} {
			if _, ok := body[banned]; ok {
				t.Errorf("sent unsupported field %q", banned)
			}
		}
		in := body["input"].([]any)
		types := []string{}
		for _, it := range in {
			m := it.(map[string]any)
			types = append(types, m["type"].(string))
			if m["role"] == "system" {
				t.Error("system role message must not be sent")
			}
		}
		if strings.Join(types, ",") != "message,reasoning,message,function_call,function_call_output" {
			t.Errorf("input order %v", types)
		}
		if body["instructions"] != "be good" {
			t.Errorf("instructions %v", body["instructions"])
		}
	})
	defer srv.Close()

	c := &ResponsesClient{BaseURL: srv.URL + "/v1/", Creds: APIKey("k")}
	var text, reasoning strings.Builder
	res, err := c.Stream(context.Background(), Request{Model: "gpt-x", Instructions: "be good", Messages: transcript,
		Tools: []ToolSpec{{Name: "shell", Parameters: json.RawMessage(`{"type":"object"}`)}}, ReasoningEffort: "medium"},
		func(e Event) {
			if e.Kind == EventText {
				text.WriteString(e.Delta)
			} else {
				reasoning.WriteString(e.Delta)
			}
		})
	if err != nil {
		t.Fatal(err)
	}
	if text.String() != "Hello" || reasoning.String() != "thinking" || res.Message.Text != "Hello" {
		t.Fatalf("text=%q reasoning=%q msg=%q", text.String(), reasoning.String(), res.Message.Text)
	}
	if len(res.Message.ToolCalls) != 1 || res.Message.ToolCalls[0].ID != "call_9" || res.Message.ToolCalls[0].Arguments != `{"command":"ls"}` {
		t.Fatalf("calls %+v", res.Message.ToolCalls)
	}
	if len(res.Message.Reasoning) != 1 || !strings.Contains(string(res.Message.Reasoning[0]), "enc2") {
		t.Fatalf("reasoning items %s", res.Message.Reasoning)
	}
	if res.Usage != (Usage{InputTokens: 120, OutputTokens: 30, CachedTokens: 100}) {
		t.Fatalf("usage %+v", res.Usage)
	}
}

func TestResponsesErrors(t *testing.T) {
	srv := sseServer(t, "/responses", []string{
		`data: {"type":"error","code":"subscription_sharing_usage_limit_exceeded","message":"weekly cap"}`,
	}, nil)
	defer srv.Close()
	_, err := (&ResponsesClient{BaseURL: srv.URL}).Stream(context.Background(), Request{}, func(Event) {})
	var se *StreamError
	if !errors.As(err, &se) || se.Code != "subscription_sharing_usage_limit_exceeded" || Retryable(err) {
		t.Fatalf("err %v", err)
	}

	bad := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.WriteHeader(429)
		_, _ = io.WriteString(w, `{"error":{"code":"rate_limit_exceeded","message":"slow down"}}`)
	}))
	defer bad.Close()
	_, err = (&ResponsesClient{BaseURL: bad.URL}).Stream(context.Background(), Request{}, func(Event) {})
	var he *HTTPError
	if !errors.As(err, &he) || he.Status != 429 || he.Code != "rate_limit_exceeded" || !Retryable(err) {
		t.Fatalf("http err %v", err)
	}

	trunc := sseServer(t, "/responses", []string{`data: {"type":"response.output_text.delta","delta":"x"}`}, nil)
	defer trunc.Close()
	if _, err := (&ResponsesClient{BaseURL: trunc.URL}).Stream(context.Background(), Request{}, func(Event) {}); !Retryable(err) {
		t.Fatalf("truncated stream should be retryable: %v", err)
	}
}

func TestChatStreamAccumulatesToolCalls(t *testing.T) {
	frames := []string{
		`data: {"choices":[{"delta":{"reasoning_content":"hmm"}}]}`,
		`data: {"choices":[{"delta":{"content":"On it."}}]}`,
		`data: {"choices":[{"delta":{"tool_calls":[{"index":0,"id":"c1","function":{"name":"grep","arguments":"{\"pat"}}]}}]}`,
		`data: {"choices":[{"delta":{"tool_calls":[{"index":1,"id":"c2","function":{"name":"read","arguments":"{}"}}]}}]}`,
		`data: {"choices":[{"delta":{"tool_calls":[{"index":0,"function":{"arguments":"tern\":\"x\"}"}}]}}]}`,
		`data: {"choices":[{"delta":{},"finish_reason":"tool_calls"}]}`,
		`data: {"choices":[],"usage":{"prompt_tokens":50,"completion_tokens":7,"prompt_tokens_details":{"cached_tokens":10}}}`,
		`data: [DONE]`,
	}
	srv := sseServer(t, "/v1/chat/completions", frames, func(body map[string]any, r *http.Request) {
		msgs := body["messages"].([]any)
		if len(msgs) != 4 || msgs[0].(map[string]any)["role"] != "system" {
			t.Errorf("messages %v", msgs)
		}
		asst := msgs[2].(map[string]any)
		if asst["tool_calls"] == nil || msgs[3].(map[string]any)["tool_call_id"] != "call_1" {
			t.Errorf("assistant/tool wire %v", msgs)
		}
	})
	defer srv.Close()

	var reasoning string
	res, err := (&ChatClient{BaseURL: srv.URL + "/v1"}).Stream(context.Background(),
		Request{Model: "m", Instructions: "sys", Messages: transcript}, func(e Event) {
			if e.Kind == EventReasoning {
				reasoning += e.Delta
			}
		})
	if err != nil {
		t.Fatal(err)
	}
	if res.Message.Text != "On it." || reasoning != "hmm" {
		t.Fatalf("text %q reasoning %q", res.Message.Text, reasoning)
	}
	calls := res.Message.ToolCalls
	if len(calls) != 2 || calls[0].Name != "grep" || calls[0].Arguments != `{"pattern":"x"}` || calls[1].ID != "c2" {
		t.Fatalf("calls %+v", calls)
	}
	if res.Usage.InputTokens != 50 || res.Usage.CachedTokens != 10 {
		t.Fatalf("usage %+v", res.Usage)
	}
}

func TestTemperatureAndMaxOutputTokensWire(t *testing.T) {
	temp := 0.25
	// Chat Completions sends temperature and max_tokens.
	chatSrv := sseServer(t, "/v1/chat/completions", []string{
		`data: {"choices":[{"delta":{"content":"ok"},"finish_reason":"stop"}]}`,
		`data: [DONE]`,
	}, func(body map[string]any, _ *http.Request) {
		if body["temperature"] != 0.25 || body["max_tokens"] != float64(512) || body["reasoning_effort"] != "low" {
			t.Errorf("chat body = %v", body)
		}
	})
	defer chatSrv.Close()
	if _, err := (&ChatClient{BaseURL: chatSrv.URL + "/v1"}).Stream(context.Background(),
		Request{Model: "m", ReasoningEffort: "low", Temperature: &temp, MaxOutputTokens: 512}, func(Event) {}); err != nil {
		t.Fatal(err)
	}

	// Responses API sends temperature and max_output_tokens unless OmitUnsupported is true.
	respSrv := sseServer(t, "/v1/responses", []string{
		`data: {"type":"response.output_text.delta","delta":"ok"}`,
		`data: {"type":"response.completed","response":{}}`,
	}, func(body map[string]any, _ *http.Request) {
		if body["temperature"] != 0.25 || body["max_output_tokens"] != float64(512) {
			t.Errorf("responses body = %v", body)
		}
	})
	defer respSrv.Close()
	if _, err := (&ResponsesClient{BaseURL: respSrv.URL + "/v1"}).Stream(context.Background(),
		Request{Model: "m", Temperature: &temp, MaxOutputTokens: 512}, func(Event) {}); err != nil {
		t.Fatal(err)
	}

	// OmitUnsupported omits temperature and max_output_tokens.
	omitSrv := sseServer(t, "/v1/responses", []string{
		`data: {"type":"response.output_text.delta","delta":"ok"}`,
		`data: {"type":"response.completed","response":{}}`,
	}, func(body map[string]any, _ *http.Request) {
		if _, ok := body["temperature"]; ok {
			t.Errorf("expected temperature omitted")
		}
		if _, ok := body["max_output_tokens"]; ok {
			t.Errorf("expected max_output_tokens omitted")
		}
	})
	defer omitSrv.Close()
	if _, err := (&ResponsesClient{BaseURL: omitSrv.URL + "/v1", OmitUnsupported: true}).Stream(context.Background(),
		Request{Model: "m", Temperature: &temp, MaxOutputTokens: 512}, func(Event) {}); err != nil {
		t.Fatal(err)
	}
}

func TestRetryAfterHeaderParsed(t *testing.T) {
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Retry-After", "3")
		w.WriteHeader(429)
		_, _ = io.WriteString(w, `{"error":{"message":"rate limited"}}`)
	}))
	defer srv.Close()
	_, err := (&ChatClient{BaseURL: srv.URL}).Stream(context.Background(), Request{Model: "m"}, func(Event) {})
	var he *HTTPError
	if !errors.As(err, &he) || he.RetryAfter != 3*time.Second {
		t.Fatalf("err = %v", err)
	}
}
