// Package types holds the wire-level data model shared by every orchestrator
// package. JSON tags mirror the original TypeScript `types.ts` exactly so the
// JSONL thread files, HTTP responses and WebSocket frames stay byte-compatible
// with agent-ui and existing ~/.ripple data.
package types

// ProviderID identifies a BYOS coding-agent provider.
type ProviderID string

const (
	ProviderRipple      ProviderID = "ripple"
	ProviderOpenCode    ProviderID = "opencode"
	ProviderCodex       ProviderID = "codex"
	ProviderAntigravity ProviderID = "antigravity"
)

// BrowserSignalType enumerates out-of-band browser signals surfaced to agents.
type BrowserSignalType string

const (
	SignalPopup        BrowserSignalType = "popup"
	SignalDownload     BrowserSignalType = "download"
	SignalDialog       BrowserSignalType = "dialog"
	SignalConsoleError BrowserSignalType = "console_error"
	SignalMFADetected  BrowserSignalType = "mfa_detected"
)

// BrowserSignal is a popup/download/dialog/console/MFA notification.
type BrowserSignal struct {
	Type      BrowserSignalType `json:"type"`
	Detail    string            `json:"detail"`
	URL       string            `json:"url,omitempty"`
	Timestamp int64             `json:"timestamp"`
}

// EventType is the discriminator of AgentEvent.
type EventType string

const (
	EventTurnStart        EventType = "turn.start"
	EventThinking         EventType = "thinking"
	EventMessageDelta     EventType = "message.delta"
	EventToolCall         EventType = "tool.call"
	EventApprovalRequired EventType = "tool.approval_required"
	EventToolResult       EventType = "tool.result"
	EventBrowserSignal    EventType = "browser.signal"
	EventPlanUpdated      EventType = "plan.updated"
	EventTurnCompleted    EventType = "turn.completed"
)

// TodoItem is one step in the agent's visible plan.
type TodoItem struct {
	Content string `json:"content"`
	Status  string `json:"status"` // pending, in_progress, done
}

// Usage reports token accounting for a completed turn.
type Usage struct {
	InputTokens  int  `json:"inputTokens"`
	OutputTokens int  `json:"outputTokens"`
	CachedTokens *int `json:"cachedTokens,omitempty"`
}

// AgentEvent is the flattened form of the TypeScript discriminated union.
// Only the fields relevant to Type are populated; the rest are omitted on the
// wire. Fields whose zero value is meaningful for a variant (delta, prompt,
// output, ok) are pointers so an empty string or false still serializes.
//
// ParentID is always serialized (null for roots), matching `parentId: string | null`.
type AgentEvent struct {
	ID        string    `json:"id"`
	ParentID  *string   `json:"parentId"`
	ThreadID  string    `json:"threadId"`
	Timestamp int64     `json:"timestamp"`
	Type      EventType `json:"type"`

	// turn.start
	Provider     ProviderID `json:"provider,omitempty"`
	Model        string     `json:"model,omitempty"`
	Prompt       *string    `json:"prompt,omitempty"`
	CheckpointID string     `json:"checkpointId,omitempty"`

	// thinking / message.delta
	Delta *string `json:"delta,omitempty"`

	// tool.call / tool.approval_required / tool.result
	CallID     string         `json:"callId,omitempty"`
	ToolName   string         `json:"toolName,omitempty"`
	Input      map[string]any `json:"input,omitempty"`
	ApprovalID string         `json:"approvalId,omitempty"`
	Action     string         `json:"action,omitempty"`
	Reason     string         `json:"reason,omitempty"`
	RiskTier   int            `json:"riskTier,omitempty"`
	Metadata   map[string]any `json:"metadata,omitempty"`
	OK         *bool          `json:"ok,omitempty"`
	Output     *string        `json:"output,omitempty"`
	// ArtifactPath is set when a tool output was offloaded to disk.
	ArtifactPath string `json:"artifactPath,omitempty"`

	// browser.signal
	Signal *BrowserSignal `json:"signal,omitempty"`

	// plan.updated
	Todos []TodoItem `json:"todos,omitempty"`

	// turn.completed
	Usage       *Usage `json:"usage,omitempty"`
	DiffSummary string `json:"diffSummary,omitempty"`
	Error       string `json:"error,omitempty"`
}

// ThreadMetadata is one entry of ~/.ripple/threads/index.json.
type ThreadMetadata struct {
	ThreadID     string     `json:"threadId"`
	Title        string     `json:"title"`
	RepoPath     string     `json:"repoPath"`
	WorktreePath string     `json:"worktreePath,omitempty"`
	DevPort      int        `json:"devPort,omitempty"`
	ContainerID  string     `json:"containerId"`
	Provider     ProviderID `json:"provider"`
	Model        string     `json:"model,omitempty"`
	CreatedAt    int64      `json:"createdAt"`
	UpdatedAt    int64      `json:"updatedAt"`
}

// ApprovalDecision is the user's answer to a tool.approval_required event.
type ApprovalDecision struct {
	ApprovalID string `json:"approvalId"`
	Approved   bool   `json:"approved"`
	DecidedAt  int64  `json:"decidedAt"`
	Reason     string `json:"reason,omitempty"`
}

// Ptr returns a pointer to v; handy for the optional pointer fields above.
func Ptr[T any](v T) *T { return &v }

// Root is the nil parent marker for root events.
var Root *string
