// Package llm is Ripple's provider-neutral model layer. It speaks two wire
// protocols with streaming tool calls:
//
//   - OpenAI Responses API (ChatGPT plan via Sign in with ChatGPT, OpenAI keys)
//   - OpenAI-compatible Chat Completions (any compatible endpoint, OpenCode Go,
//     Ripple's own subscription gateway)
//
// The agent loop only sees Message, ToolSpec and Event.
package llm

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"net/http"
	"time"
)

// Role of a transcript message.
type Role string

const (
	RoleUser      Role = "user"
	RoleAssistant Role = "assistant"
	RoleTool      Role = "tool"
)

// ToolCall is a model-requested function call.
type ToolCall struct {
	ID        string `json:"id"`
	Name      string `json:"name"`
	Arguments string `json:"arguments"` // raw JSON
}

// Message is one transcript entry.
//   - user:      Text
//   - assistant: Text and/or ToolCalls; Reasoning holds provider-opaque
//     reasoning items (Responses API encrypted_content) replayed verbatim
//   - tool:      ToolCallID + Text (the tool output)
type Message struct {
	Role       Role              `json:"role"`
	Text       string            `json:"text,omitempty"`
	ToolCalls  []ToolCall        `json:"toolCalls,omitempty"`
	ToolCallID string            `json:"toolCallId,omitempty"`
	Reasoning  []json.RawMessage `json:"reasoning,omitempty"`
}

// ToolSpec advertises a function tool.
type ToolSpec struct {
	Name        string          `json:"name"`
	Description string          `json:"description"`
	Parameters  json.RawMessage `json:"parameters"`
}

// Request is one model call.
type Request struct {
	Model           string
	Instructions    string // system prompt
	Messages        []Message
	Tools           []ToolSpec
	ReasoningEffort string   // "", minimal, low, medium, high
	Temperature     *float64 // nil = provider default
	MaxOutputTokens int      // 0 = provider default
}

// Usage is token accounting for one call.
type Usage struct {
	InputTokens  int `json:"inputTokens"`
	OutputTokens int `json:"outputTokens"`
	CachedTokens int `json:"cachedTokens"`
}

// EventKind discriminates streaming events.
type EventKind int

const (
	EventText EventKind = iota + 1
	EventReasoning
)

// Event is a streaming delta.
type Event struct {
	Kind  EventKind
	Delta string
}

// Result is the completed assistant turn.
type Result struct {
	Message Message
	Usage   Usage
}

// Client streams one model call, invoking onEvent for deltas, and returns the
// assembled assistant message.
type Client interface {
	Stream(ctx context.Context, req Request, onEvent func(Event)) (Result, error)
}

// Credentials supplies the bearer token (and extra headers) per request so
// OAuth tokens can refresh transparently.
type Credentials interface {
	Authorize(ctx context.Context, h http.Header) error
}

// APIKey is a static bearer token; empty means no Authorization header.
type APIKey string

func (k APIKey) Authorize(_ context.Context, h http.Header) error {
	if k != "" {
		h.Set("Authorization", "Bearer "+string(k))
	}
	return nil
}

// HTTPError is a non-2xx model response.
type HTTPError struct {
	Status     int
	Body       string
	Code       string        // provider error code, when present
	RetryAfter time.Duration // parsed from Retry-After header, when present
}

func (e *HTTPError) Error() string {
	if e.Code != "" {
		return fmt.Sprintf("model API %d (%s): %s", e.Status, e.Code, e.Body)
	}
	return fmt.Sprintf("model API %d: %s", e.Status, e.Body)
}

// Retryable reports whether err is worth retrying (rate limits, 5xx, network).
func Retryable(err error) bool {
	var he *HTTPError
	if errors.As(err, &he) {
		return he.Status == 429 || he.Status >= 500
	}
	if errors.Is(err, context.Canceled) || errors.Is(err, context.DeadlineExceeded) {
		return false
	}
	var se *StreamError
	if errors.As(err, &se) {
		return se.Retryable
	}
	return err != nil
}

// StreamError is an error event received mid-stream.
type StreamError struct {
	Code      string
	Message   string
	Retryable bool
}

func (e *StreamError) Error() string {
	if e.Code != "" {
		return e.Code + ": " + e.Message
	}
	return e.Message
}

// defaultHTTP has no overall timeout (streams are long); dial/header limits only.
var defaultHTTP = &http.Client{Transport: &http.Transport{
	Proxy:                 http.ProxyFromEnvironment,
	ResponseHeaderTimeout: 120 * time.Second,
	IdleConnTimeout:       90 * time.Second,
	ForceAttemptHTTP2:     true,
}}
