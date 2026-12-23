package config

import (
	"context"
	"errors"
	"fmt"
	"net/http"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/providers"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/types"
)

// Backend implements agent.Backend over the configured profiles.
type Backend struct {
	Store   *Store
	Secrets Secrets
	ChatGPT *ChatGPTAuth
	HTTP    *http.Client // optional, for model calls
}

// NewBackend wires a backend; secrets default to the macOS Keychain.
func NewBackend(store *Store, secrets Secrets) *Backend {
	if secrets == nil {
		secrets = Keychain{}
	}
	return &Backend{Store: store, Secrets: secrets, ChatGPT: &ChatGPTAuth{Secrets: secrets, Store: store}}
}

// SplitModel parses "profile/model" or a bare model for the default profile.
// A bare value matching a profile id selects that profile's default model.
func SplitModel(f File, model string) (Profile, string, error) {
	if model != "" {
		if p, ok := f.Get(model); ok {
			return p, p.Model, nil
		}
		for i := 0; i < len(model); i++ {
			if model[i] == '/' {
				if p, ok := f.Get(model[:i]); ok {
					return p, model[i+1:], nil
				}
				break
			}
		}
	}
	p, ok := f.Get("")
	if !ok {
		return Profile{}, "", errors.New("no model provider configured")
	}
	if model == "" {
		model = p.Model
	}
	return p, model, nil
}

// Resolve implements agent.Backend.
func (b *Backend) Resolve(ctx context.Context, model string) (llm.Client, agent.ModelInfo, error) {
	f, err := b.Store.Load()
	if err != nil {
		return nil, agent.ModelInfo{}, err
	}
	p, m, err := SplitModel(f, model)
	if err != nil {
		return nil, agent.ModelInfo{}, err
	}
	if m == "" {
		return nil, agent.ModelInfo{}, fmt.Errorf("profile %q has no model set; choose a model in settings", p.ID)
	}
	creds, err := b.credentials(ctx, p)
	if err != nil {
		return nil, agent.ModelInfo{}, err
	}
	info := agent.ModelInfo{
		Model:           m,
		ContextWindow:   p.ContextWindow,
		ReasoningEffort: p.ReasoningEffort,
		Temperature:     p.Temperature,
		MaxOutputTokens: p.MaxOutputTokens,
	}
	var hdrs http.Header
	if len(p.Headers) > 0 {
		hdrs = make(http.Header, len(p.Headers))
		for k, v := range p.Headers {
			hdrs.Set(k, v)
		}
	}
	if p.Wire == WireResponses {
		return &llm.ResponsesClient{
			BaseURL:         p.BaseURL,
			Creds:           creds,
			Headers:         hdrs,
			HTTP:            b.HTTP,
			OmitUnsupported: p.Kind == KindChatGPT,
		}, info, nil
	}
	return &llm.ChatClient{BaseURL: p.BaseURL, Creds: creds, Headers: hdrs, HTTP: b.HTTP}, info, nil
}

func (b *Backend) credentials(ctx context.Context, p Profile) (llm.Credentials, error) {
	if p.Kind == KindChatGPT {
		if _, err := b.ChatGPT.AccessToken(ctx, p, false); err != nil {
			return nil, err
		}
		return chatGPTCreds{auth: b.ChatGPT, prof: p}, nil
	}
	cred, err := b.Secrets.Get(ctx, p.ID)
	if errors.Is(err, ErrNoCredential) {
		if p.Kind == KindRipple {
			return nil, errors.New("sign in to your Ripple account to use the Ripple agent")
		}
		return llm.APIKey(""), nil // keyless local endpoints
	}
	if err != nil {
		return nil, err
	}
	key := cred.APIKey
	if key.Empty() {
		key = cred.AccessToken
	}
	return llm.APIKey(key.Reveal()), nil
}

type chatGPTCreds struct {
	auth *ChatGPTAuth
	prof Profile
}

func (c chatGPTCreds) Authorize(ctx context.Context, h http.Header) error {
	tok, err := c.auth.AccessToken(ctx, c.prof, false)
	if err != nil {
		return err
	}
	h.Set("Authorization", "Bearer "+tok)
	return nil
}

// ProfileStatus is the UI view of a profile (no secrets).
type ProfileStatus struct {
	Profile
	Default    bool   `json:"default"`
	Configured bool   `json:"configured"` // has a key/token, or needs none
	HasKey     bool   `json:"hasKey"`
	KeyHint    string `json:"keyHint,omitempty"`
}

func maskKeyHint(cred Credential) string {
	k := cred.APIKey.Reveal()
	if k == "" {
		k = cred.AccessToken.Reveal()
	}
	if k == "" {
		return ""
	}
	if len(k) <= 4 {
		return "…"
	}
	return "…" + k[len(k)-4:]
}

// Statuses lists every profile with sign-in state.
func (b *Backend) Statuses(ctx context.Context) ([]ProfileStatus, File, error) {
	f, err := b.Store.Load()
	if err != nil {
		return nil, f, err
	}
	out := make([]ProfileStatus, 0, len(f.Profiles))
	for _, p := range f.Profiles {
		cred, err := b.Secrets.Get(ctx, p.ID)
		hasKey := err == nil && !cred.Empty()
		ok := hasKey
		if p.Kind == KindCompat && errors.Is(err, ErrNoCredential) {
			ok = true // keyless endpoints (local models) are allowed
		}
		var hint string
		if hasKey {
			hint = maskKeyHint(cred)
		}
		out = append(out, ProfileStatus{
			Profile:    p,
			Default:    p.ID == f.Default,
			Configured: ok,
			HasKey:     hasKey,
			KeyHint:    hint,
		})
	}
	return out, f, nil
}

// Status implements agent.Backend.
func (b *Backend) Status(ctx context.Context) providers.AuthStatus {
	st := providers.AuthStatus{Provider: types.ProviderRipple, Installed: true}
	list, f, err := b.Statuses(ctx)
	if err != nil {
		st.Detail = err.Error()
		return st
	}
	for _, p := range list {
		if p.ID == f.Default {
			st.Authenticated = p.Configured
			label := p.Label
			if label == "" {
				label = p.ID
			}
			if p.Configured {
				st.Detail = "Using " + label
				if p.Account != "" {
					st.Detail += " (" + p.Account + ")"
				}
			} else {
				st.Detail = "Sign in to " + label
			}
		}
	}
	return st
}
