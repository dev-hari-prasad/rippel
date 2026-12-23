// Package config manages the Ripple agent's model providers ("profiles"):
// Ripple's own subscription (default), Sign in with ChatGPT plan usage, and
// any OpenAI-compatible endpoint (OpenCode Go is a preset of that).
//
// Non-secret settings live in ~/.ripple/agent.json (0600). API keys and OAuth
// tokens live only in the macOS Keychain (Secrets), never in that file, logs,
// events or HTTP responses.
package config

import (
	"encoding/json"
	"errors"
	"fmt"
	"net/url"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"sync"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
)

// Kind selects the auth + wire behaviour of a profile.
type Kind string

const (
	KindRipple  Kind = "ripple"            // Ripple subscription (bearer token from the browser's Ripple account)
	KindChatGPT Kind = "chatgpt"           // Sign in with ChatGPT plan usage (OAuth, Responses API)
	KindCompat  Kind = "openai-compatible" // any OpenAI-compatible endpoint with an optional API key
)

// Wire protocol for a profile.
const (
	WireResponses = "responses"
	WireChat      = "chat"
)

// Profile is one configured model provider. It never holds secrets.
type Profile struct {
	ID              string            `json:"id"`
	Kind            Kind              `json:"kind"`
	Label           string            `json:"label,omitempty"`
	BaseURL         string            `json:"baseUrl,omitempty"`
	Wire            string            `json:"wire,omitempty"`
	Model           string            `json:"model,omitempty"`
	ContextWindow   int               `json:"contextWindow,omitempty"`
	ReasoningEffort string            `json:"reasoningEffort,omitempty"`
	Temperature     *float64          `json:"temperature,omitempty"`
	MaxOutputTokens int               `json:"maxOutputTokens,omitempty"`
	Headers         map[string]string `json:"headers,omitempty"`
	// ChatGPT: the client id OpenAI issued to this installation for this
	// account (not a secret), plus the account label shown in the UI.
	ClientID string `json:"clientId,omitempty"`
	Account  string `json:"account,omitempty"`
}

// File is the persisted agent.json.
type File struct {
	Default            string    `json:"default"`
	Approval           string    `json:"approval,omitempty"`
	MaxSteps           int       `json:"maxSteps,omitempty"`
	WebFetchEnabled    *bool     `json:"webFetchEnabled,omitempty"`
	ParallelTools      *bool     `json:"parallelTools,omitempty"`
	CustomInstructions string    `json:"customInstructions,omitempty"`
	HostID             string    `json:"hostId"` // stable per-installation id (ext_agent_host_id)
	Profiles           []Profile `json:"profiles"`
}

// EffectiveWebFetchEnabled returns whether web_fetch is enabled (default true).
func (f File) EffectiveWebFetchEnabled() bool {
	return f.WebFetchEnabled == nil || *f.WebFetchEnabled
}

// EffectiveParallelTools returns whether parallel read tools are enabled (default true).
func (f File) EffectiveParallelTools() bool {
	return f.ParallelTools == nil || *f.ParallelTools
}

// Defaults for the built-in presets; every value can be overridden per profile.
var (
	RippleBaseURL  = envOr("RIPPLE_API_BASE", "https://api.ripple.dev/v1")
	OpenAIBaseURL  = "https://api.openai.com/v1"
	OpenCodeGoBase = "https://opencode.ai/zen/go/v1" // unverified preset: editable in settings
)

func envOr(k, def string) string {
	if v := os.Getenv(k); v != "" {
		return v
	}
	return def
}

// Presets are offered by the UI when adding a provider.
func Presets() []Profile {
	return []Profile{
		{ID: "ripple", Kind: KindRipple, Label: "Ripple", BaseURL: RippleBaseURL, Wire: WireChat, Model: "ripple-auto"},
		{ID: "chatgpt", Kind: KindChatGPT, Label: "ChatGPT", BaseURL: OpenAIBaseURL, Wire: WireResponses, Model: "gpt-5.5", ContextWindow: 272_000, ReasoningEffort: "medium"},
		{ID: "openai", Kind: KindCompat, Label: "OpenAI", BaseURL: OpenAIBaseURL, Wire: WireResponses, Model: "gpt-5.5", ContextWindow: 272_000},
		{ID: "openrouter", Kind: KindCompat, Label: "OpenRouter", BaseURL: "https://openrouter.ai/api/v1", Wire: WireChat, Model: "anthropic/claude-sonnet-4"},
		{ID: "groq", Kind: KindCompat, Label: "Groq", BaseURL: "https://api.groq.com/openai/v1", Wire: WireChat, Model: "llama-3.3-70b-versatile"},
		{ID: "together", Kind: KindCompat, Label: "Together", BaseURL: "https://api.together.xyz/v1", Wire: WireChat, Model: "meta-llama/Llama-3.3-70B-Instruct-Turbo"},
		{ID: "deepseek", Kind: KindCompat, Label: "DeepSeek", BaseURL: "https://api.deepseek.com/v1", Wire: WireChat, Model: "deepseek-chat"},
		{ID: "mistral", Kind: KindCompat, Label: "Mistral", BaseURL: "https://api.mistral.ai/v1", Wire: WireChat, Model: "mistral-large-latest"},
		{ID: "gemini", Kind: KindCompat, Label: "Google Gemini", BaseURL: "https://generativelanguage.googleapis.com/v1beta/openai", Wire: WireChat, Model: "gemini-2.5-flash"},
		{ID: "xai", Kind: KindCompat, Label: "xAI", BaseURL: "https://api.x.ai/v1", Wire: WireChat, Model: "grok-3"},
		{ID: "ollama", Kind: KindCompat, Label: "Ollama", BaseURL: "http://127.0.0.1:11434/v1", Wire: WireChat},
		{ID: "lmstudio", Kind: KindCompat, Label: "LM Studio", BaseURL: "http://127.0.0.1:1234/v1", Wire: WireChat},
		{ID: "opencode-go", Kind: KindCompat, Label: "OpenCode Go", BaseURL: OpenCodeGoBase, Wire: WireChat},
		{ID: "custom", Kind: KindCompat, Label: "OpenAI-compatible", BaseURL: "https://api.example.com/v1", Wire: WireChat},
	}
}

var idRe = regexp.MustCompile(`^[a-z0-9][a-z0-9_-]{0,63}$`)

// Validate checks a profile before saving.
func (p *Profile) Validate() error {
	if !idRe.MatchString(p.ID) {
		return errors.New("profile id must be 1-64 chars of a-z, 0-9, _ or -")
	}
	switch p.Kind {
	case KindRipple, KindChatGPT, KindCompat:
	default:
		return fmt.Errorf("unknown profile kind %q", p.Kind)
	}
	if p.Wire == "" {
		p.Wire = WireChat
		if p.Kind == KindChatGPT {
			p.Wire = WireResponses
		}
	}
	if p.Wire != WireChat && p.Wire != WireResponses {
		return fmt.Errorf("wire must be %q or %q", WireChat, WireResponses)
	}
	if p.Kind == KindChatGPT && p.Wire != WireResponses {
		return errors.New("ChatGPT plan usage requires the responses wire")
	}
	if p.BaseURL == "" {
		switch p.Kind {
		case KindRipple:
			p.BaseURL = RippleBaseURL
		case KindChatGPT:
			p.BaseURL = OpenAIBaseURL
		default:
			return errors.New("baseUrl is required")
		}
	}
	if u, err := url.Parse(p.BaseURL); err != nil || (u.Scheme != "http" && u.Scheme != "https") || u.Host == "" {
		return errors.New("baseUrl must be a valid http or https URL")
	}
	if p.Temperature != nil && (*p.Temperature < 0 || *p.Temperature > 2) {
		return errors.New("temperature must be between 0 and 2")
	}
	if p.MaxOutputTokens < 0 {
		return errors.New("maxOutputTokens must be non-negative")
	}
	for k, v := range p.Headers {
		if strings.TrimSpace(k) == "" || strings.ContainsAny(k, "\r\n:") || strings.ContainsAny(v, "\r\n") {
			return fmt.Errorf("invalid header %q", k)
		}
		if strings.EqualFold(strings.TrimSpace(k), "Authorization") {
			return errors.New("use apiKey for Authorization, not custom headers")
		}
	}
	return nil
}

// Store loads and saves agent.json.
type Store struct {
	path      string
	mu        sync.Mutex
	persisted bool
}

// NewStore uses path (typically ~/.ripple/agent.json).
func NewStore(path string) *Store { return &Store{path: path} }

// Load returns the config, seeding the Ripple preset on first run.
func (s *Store) Load() (File, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	f, err := s.load()
	if err == nil && !s.persisted {
		// The host id must be stable across sign-ins: persist it on first use.
		if _, statErr := os.Stat(s.path); errors.Is(statErr, os.ErrNotExist) {
			err = s.save(f)
		}
		s.persisted = err == nil
	}
	return f, err
}

func (s *Store) load() (File, error) {
	var f File
	raw, err := os.ReadFile(s.path)
	switch {
	case errors.Is(err, os.ErrNotExist):
	case err != nil:
		return f, err
	default:
		if err := json.Unmarshal(raw, &f); err != nil {
			return f, fmt.Errorf("parse %s: %w", s.path, err)
		}
	}
	if f.HostID == "" {
		f.HostID = jsutil.RandomUUID()
	}
	if len(f.Profiles) == 0 {
		f.Profiles = []Profile{Presets()[0]}
	}
	if f.Default == "" || f.find(f.Default) < 0 {
		f.Default = f.Profiles[0].ID
	}
	return f, nil
}

// Update applies fn under the lock and saves atomically (0600).
func (s *Store) Update(fn func(*File) error) (File, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	f, err := s.load()
	if err != nil {
		return f, err
	}
	if err := fn(&f); err != nil {
		return f, err
	}
	if len(f.Profiles) > 0 && f.find(f.Default) < 0 {
		f.Default = f.Profiles[0].ID
	}
	return f, s.save(f)
}

func (s *Store) save(f File) error {
	raw, err := json.MarshalIndent(f, "", "  ")
	if err != nil {
		return err
	}
	if err := os.MkdirAll(filepath.Dir(s.path), 0o700); err != nil {
		return err
	}
	tmp := s.path + ".tmp"
	if err := os.WriteFile(tmp, raw, 0o600); err != nil {
		return err
	}
	return os.Rename(tmp, s.path)
}

func (f *File) find(id string) int {
	for i, p := range f.Profiles {
		if p.ID == id {
			return i
		}
	}
	return -1
}

// Get returns a profile by id ("" = default).
func (f *File) Get(id string) (Profile, bool) {
	if id == "" {
		id = f.Default
	}
	if i := f.find(id); i >= 0 {
		return f.Profiles[i], true
	}
	return Profile{}, false
}

// Upsert inserts or replaces a profile.
func (f *File) Upsert(p Profile) {
	if i := f.find(p.ID); i >= 0 {
		f.Profiles[i] = p
		return
	}
	f.Profiles = append(f.Profiles, p)
}

// Remove deletes a profile; false if missing.
func (f *File) Remove(id string) bool {
	i := f.find(id)
	if i < 0 {
		return false
	}
	f.Profiles = append(f.Profiles[:i], f.Profiles[i+1:]...)
	return true
}
