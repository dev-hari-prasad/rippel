package config

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"sort"
	"strings"
	"sync"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
)

// Handler serves the authenticated /agent/* settings API. Responses never
// include API keys or tokens.
//
//	GET    /agent/presets                  → {presets}
//	GET    /agent/profiles                 → {profiles, presets, default, approval, maxSteps, webFetchEnabled, parallelTools, customInstructions}
//	POST   /agent/profiles                 {…Profile, apiKey?} → upsert (key → Keychain)
//	PATCH  /agent/profiles/:id             partial update (key → Keychain)
//	DELETE /agent/profiles/:id             → remove profile and its secret
//	POST   /agent/profiles/:id/default     → make default
//	GET    /agent/profiles/:id/models      → {models: [...]}
//	POST   /agent/profiles/:id/test        → {ok, latencyMs, error?}
//	POST   /agent/profiles/:id/login       → ChatGPT: {authorizeUrl} for the user to open
//	POST   /agent/profiles/:id/logout      → revoke + forget tokens
//	PATCH  /agent/settings                 {approval?, maxSteps?, webFetchEnabled?, parallelTools?, customInstructions?}
type Handler struct {
	B *Backend

	mu     sync.Mutex
	logins map[string]*LoginSession
}

type apiError struct {
	status int
	msg    string
}

func (e *apiError) Error() string { return e.msg }

func bad(msg string) error { return &apiError{http.StatusBadRequest, msg} }

func (h *Handler) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	err := h.route(w, r)
	if err == nil {
		return
	}
	status := http.StatusInternalServerError
	var ae *apiError
	if errors.As(err, &ae) {
		status = ae.status
	}
	writeJSON(w, status, map[string]any{"error": err.Error()})
}

func writeJSON(w http.ResponseWriter, status int, v any) {
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(status)
	_ = json.NewEncoder(w).Encode(v)
}

func (h *Handler) list(ctx context.Context, w http.ResponseWriter) error {
	st, f, err := h.B.Statuses(ctx)
	if err != nil {
		return err
	}
	maxSteps := f.MaxSteps
	if maxSteps <= 0 {
		maxSteps = 200
	}
	writeJSON(w, 200, map[string]any{
		"profiles":           st,
		"presets":            Presets(),
		"default":            f.Default,
		"approval":           f.Approval,
		"maxSteps":           maxSteps,
		"webFetchEnabled":    f.EffectiveWebFetchEnabled(),
		"parallelTools":      f.EffectiveParallelTools(),
		"customInstructions": f.CustomInstructions,
	})
	return nil
}

func (h *Handler) route(w http.ResponseWriter, r *http.Request) error {
	ctx := r.Context()
	path := strings.TrimSuffix(r.URL.Path, "/")
	switch {
	case path == "/agent/presets" && r.Method == http.MethodGet:
		writeJSON(w, 200, map[string]any{"presets": Presets()})
		return nil

	case path == "/agent/profiles" && r.Method == http.MethodGet:
		return h.list(ctx, w)

	case path == "/agent/profiles" && r.Method == http.MethodPost:
		var body struct {
			Profile
			APIKey *string `json:"apiKey"`
		}
		if err := json.NewDecoder(io.LimitReader(r.Body, 64<<10)).Decode(&body); err != nil {
			return bad("invalid JSON body")
		}
		p := body.Profile
		if err := p.Validate(); err != nil {
			return bad(err.Error())
		}
		if body.APIKey != nil {
			if p.Kind == KindChatGPT {
				return bad("ChatGPT profiles use sign-in, not API keys")
			}
			key := strings.TrimSpace(*body.APIKey)
			var err error
			if key == "" {
				err = h.B.Secrets.Delete(ctx, p.ID)
			} else {
				err = h.B.Secrets.Set(ctx, p.ID, Credential{APIKey: Token(key)})
			}
			if err != nil {
				return err
			}
		}
		if _, err := h.B.Store.Update(func(f *File) error {
			if old, ok := f.Get(p.ID); ok && p.Kind == KindChatGPT {
				p.ClientID, p.Account = old.ClientID, old.Account // server-owned fields
			} else if p.Kind == KindChatGPT {
				p.ClientID, p.Account = "", ""
			}
			f.Upsert(p)
			return nil
		}); err != nil {
			return err
		}
		return h.list(ctx, w)

	case path == "/agent/settings" && r.Method == http.MethodPatch:
		var body struct {
			Approval           *string `json:"approval"`
			MaxSteps           *int    `json:"maxSteps"`
			WebFetchEnabled    *bool   `json:"webFetchEnabled"`
			ParallelTools      *bool   `json:"parallelTools"`
			CustomInstructions *string `json:"customInstructions"`
		}
		if err := json.NewDecoder(io.LimitReader(r.Body, 32<<10)).Decode(&body); err != nil {
			return bad("invalid JSON body")
		}
		if body.Approval != nil {
			switch *body.Approval {
			case "auto", "ask-exec", "ask-all", "read-only":
			default:
				return bad("approval must be auto, ask-exec, ask-all or read-only")
			}
		}
		if body.MaxSteps != nil && (*body.MaxSteps < 1 || *body.MaxSteps > 1000) {
			return bad("maxSteps must be between 1 and 1000")
		}
		if _, err := h.B.Store.Update(func(f *File) error {
			if body.Approval != nil {
				f.Approval = *body.Approval
			}
			if body.MaxSteps != nil {
				f.MaxSteps = *body.MaxSteps
			}
			if body.WebFetchEnabled != nil {
				v := *body.WebFetchEnabled
				f.WebFetchEnabled = &v
			}
			if body.ParallelTools != nil {
				v := *body.ParallelTools
				f.ParallelTools = &v
			}
			if body.CustomInstructions != nil {
				f.CustomInstructions = *body.CustomInstructions
			}
			return nil
		}); err != nil {
			return err
		}
		return h.list(ctx, w)

	case strings.HasPrefix(path, "/agent/profiles/"):
		rest := strings.Split(strings.TrimPrefix(path, "/agent/profiles/"), "/")
		id := rest[0]
		action := ""
		if len(rest) > 1 {
			action = rest[1]
		}
		if len(rest) > 2 || !idRe.MatchString(id) {
			return &apiError{404, "Not found"}
		}
		f, err := h.B.Store.Load()
		if err != nil {
			return err
		}
		prof, exists := f.Get(id)
		switch {
		case action == "" && r.Method == http.MethodPatch:
			if !exists {
				return &apiError{404, "Profile not found"}
			}
			var body struct {
				Label            *string           `json:"label"`
				BaseURL          *string           `json:"baseUrl"`
				Wire             *string           `json:"wire"`
				Model            *string           `json:"model"`
				ContextWindow    *int              `json:"contextWindow"`
				ReasoningEffort  *string           `json:"reasoningEffort"`
				Temperature      *float64          `json:"temperature"`
				ClearTemperature bool              `json:"clearTemperature"`
				MaxOutputTokens  *int              `json:"maxOutputTokens"`
				Headers          map[string]string `json:"headers"`
				APIKey           *string           `json:"apiKey"`
			}
			if err := json.NewDecoder(io.LimitReader(r.Body, 64<<10)).Decode(&body); err != nil {
				return bad("invalid JSON body")
			}
			p := prof
			if body.Label != nil {
				p.Label = *body.Label
			}
			if body.BaseURL != nil {
				p.BaseURL = *body.BaseURL
			}
			if body.Wire != nil {
				p.Wire = *body.Wire
			}
			if body.Model != nil {
				p.Model = *body.Model
			}
			if body.ContextWindow != nil {
				p.ContextWindow = *body.ContextWindow
			}
			if body.ReasoningEffort != nil {
				p.ReasoningEffort = *body.ReasoningEffort
			}
			if body.ClearTemperature {
				p.Temperature = nil
			} else if body.Temperature != nil {
				v := *body.Temperature
				p.Temperature = &v
			}
			if body.MaxOutputTokens != nil {
				p.MaxOutputTokens = *body.MaxOutputTokens
			}
			if body.Headers != nil {
				p.Headers = body.Headers
			}
			if err := p.Validate(); err != nil {
				return bad(err.Error())
			}
			if body.APIKey != nil {
				if p.Kind == KindChatGPT {
					return bad("ChatGPT profiles use sign-in, not API keys")
				}
				key := strings.TrimSpace(*body.APIKey)
				var err error
				if key == "" {
					err = h.B.Secrets.Delete(ctx, p.ID)
				} else {
					err = h.B.Secrets.Set(ctx, p.ID, Credential{APIKey: Token(key)})
				}
				if err != nil {
					return err
				}
			}
			if _, err := h.B.Store.Update(func(f *File) error {
				f.Upsert(p)
				return nil
			}); err != nil {
				return err
			}
			return h.list(ctx, w)

		case action == "" && r.Method == http.MethodDelete:
			if !exists {
				return &apiError{404, "Profile not found"}
			}
			if prof.Kind == KindChatGPT {
				_ = h.B.ChatGPT.Logout(ctx, prof)
			}
			if err := h.B.Secrets.Delete(ctx, id); err != nil {
				return err
			}
			if _, err := h.B.Store.Update(func(f *File) error { f.Remove(id); return nil }); err != nil {
				return err
			}
			return h.list(ctx, w)
		case action == "default" && r.Method == http.MethodPost:
			if !exists {
				return &apiError{404, "Profile not found"}
			}
			if _, err := h.B.Store.Update(func(f *File) error { f.Default = id; return nil }); err != nil {
				return err
			}
			return h.list(ctx, w)
		case action == "models" && r.Method == http.MethodGet:
			if !exists {
				return &apiError{404, "Profile not found"}
			}
			models, err := h.fetchModels(ctx, prof)
			if err != nil {
				return &apiError{http.StatusBadGateway, h.scrubProfileSecret(ctx, prof.ID, err.Error())}
			}
			writeJSON(w, 200, map[string]any{"models": models})
			return nil

		case action == "test" && r.Method == http.MethodPost:
			if !exists {
				return &apiError{404, "Profile not found"}
			}
			var body struct {
				Model string `json:"model"`
			}
			_ = json.NewDecoder(io.LimitReader(r.Body, 4<<10)).Decode(&body)
			model := prof.Model
			if strings.TrimSpace(body.Model) != "" {
				model = strings.TrimSpace(body.Model)
			}
			if model == "" {
				return bad("profile has no model set")
			}
			start := time.Now()
			testErr := h.testProfile(ctx, prof, model)
			latencyMs := time.Since(start).Milliseconds()
			if testErr != nil {
				writeJSON(w, 200, map[string]any{
					"ok":        false,
					"latencyMs": latencyMs,
					"error":     h.scrubProfileSecret(ctx, prof.ID, testErr.Error()),
				})
				return nil
			}
			writeJSON(w, 200, map[string]any{"ok": true, "latencyMs": latencyMs})
			return nil

		case action == "login" && r.Method == http.MethodPost:
			if exists && prof.Kind != KindChatGPT {
				return bad("only ChatGPT profiles use browser sign-in")
			}
			h.mu.Lock()
			if h.logins == nil {
				h.logins = map[string]*LoginSession{}
			}
			if old := h.logins[id]; old != nil {
				old.Cancel() // frees the callback port for the new attempt
			}
			h.mu.Unlock()
			sess, err := h.B.ChatGPT.StartLogin(context.WithoutCancel(ctx), id)
			if err != nil {
				return err
			}
			h.mu.Lock()
			h.logins[id] = sess
			h.mu.Unlock()
			go func() {
				_ = sess.Wait(context.Background())
				h.mu.Lock()
				if h.logins[id] == sess {
					delete(h.logins, id)
				}
				h.mu.Unlock()
			}()
			writeJSON(w, 200, map[string]any{"authorizeUrl": sess.AuthorizeURL})
			return nil
		case action == "logout" && r.Method == http.MethodPost:
			if !exists {
				return &apiError{404, "Profile not found"}
			}
			if prof.Kind == KindChatGPT {
				if err := h.B.ChatGPT.Logout(ctx, prof); err != nil {
					return err
				}
			} else if err := h.B.Secrets.Delete(ctx, id); err != nil {
				return err
			}
			return h.list(ctx, w)
		}
	}
	return &apiError{404, "Not found"}
}

func (h *Handler) scrubProfileSecret(ctx context.Context, id, msg string) string {
	cred, err := h.B.Secrets.Get(ctx, id)
	if err != nil {
		return msg
	}
	for _, tok := range []Token{cred.APIKey, cred.AccessToken, cred.RefreshToken} {
		if s := tok.Reveal(); s != "" {
			msg = strings.ReplaceAll(msg, s, "[REDACTED]")
		}
	}
	return msg
}

func (h *Handler) fetchModels(ctx context.Context, prof Profile) ([]string, error) {
	creds, err := h.B.credentials(ctx, prof)
	if err != nil {
		return nil, err
	}
	ctx, cancel := context.WithTimeout(ctx, 15*time.Second)
	defer cancel()
	url := strings.TrimRight(prof.BaseURL, "/") + "/models"
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, url, nil)
	if err != nil {
		return nil, err
	}
	for k, v := range prof.Headers {
		req.Header.Set(k, v)
	}
	if creds != nil {
		if err := creds.Authorize(ctx, req.Header); err != nil {
			return nil, err
		}
	}
	hc := h.B.HTTP
	if hc == nil {
		hc = http.DefaultClient
	}
	res, err := hc.Do(req)
	if err != nil {
		return nil, err
	}
	defer res.Body.Close()
	raw, _ := io.ReadAll(io.LimitReader(res.Body, 2<<20))
	if res.StatusCode/100 != 2 {
		return nil, fmt.Errorf("models API %d: %s", res.StatusCode, strings.TrimSpace(string(raw)))
	}
	var parsed struct {
		Data []struct {
			ID string `json:"id"`
		} `json:"data"`
	}
	if err := json.Unmarshal(raw, &parsed); err != nil {
		return nil, fmt.Errorf("invalid models response: %w", err)
	}
	seen := map[string]bool{}
	models := make([]string, 0, len(parsed.Data))
	for _, m := range parsed.Data {
		if m.ID != "" && !seen[m.ID] {
			seen[m.ID] = true
			models = append(models, m.ID)
		}
	}
	sort.Strings(models)
	return models, nil
}

func (h *Handler) testProfile(ctx context.Context, prof Profile, model string) error {
	ctx, cancel := context.WithTimeout(ctx, 20*time.Second)
	defer cancel()
	client, _, err := h.B.Resolve(ctx, prof.ID+"/"+model)
	if err != nil {
		return err
	}
	_, err = client.Stream(ctx, llm.Request{
		Model:           model,
		Messages:        []llm.Message{{Role: llm.RoleUser, Text: "Reply with ok."}},
		MaxOutputTokens: 1,
	}, func(llm.Event) {})
	return err
}
