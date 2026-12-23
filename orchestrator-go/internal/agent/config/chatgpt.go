package config

import (
	"context"
	"crypto/rand"
	"crypto/sha256"
	"encoding/base64"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/url"
	"strings"
	"sync"
	"time"
)

// Sign in with ChatGPT (plan usage for open-source / locally run apps), per
// developers.openai.com/siwc/token-sharing-open-source: OAuth 2 + PKCE (S256)
// against auth.openai.com with a loopback redirect on 127.0.0.1, dynamic
// client registration on first sign-in, rotating refresh tokens, and model
// calls to the Responses API with store:false.
const (
	ChatGPTIssuer       = "https://auth.openai.com"
	ChatGPTResource     = "https://api.openai.com/v1"
	ChatGPTScopes       = "openid profile email offline_access resource.invoke chatgpt.tokens.use.direct"
	dynamicClientID     = "dynamic_agent_client"
	chatGPTCallbackPath = "/auth/callback"
	chatGPTDefaultPort  = 1455
	agentNameHint       = "Ripple"
)

// OIDC endpoints, discovered from the issuer with documented fallbacks.
type oidcEndpoints struct {
	Authorization string `json:"authorization_endpoint"`
	Token         string `json:"token_endpoint"`
	Revocation    string `json:"revocation_endpoint"`
}

// ChatGPTAuth runs the sign-in flow and refreshes tokens.
type ChatGPTAuth struct {
	Issuer  string // default ChatGPTIssuer (overridable for tests)
	HTTP    *http.Client
	Secrets Secrets
	Store   *Store

	mu        sync.Mutex
	endpoints *oidcEndpoints
	refreshMu sync.Map // profileID → *sync.Mutex (refreshes must be serialized)
}

func (a *ChatGPTAuth) issuer() string {
	if a.Issuer != "" {
		return strings.TrimRight(a.Issuer, "/")
	}
	return ChatGPTIssuer
}

func (a *ChatGPTAuth) http() *http.Client {
	if a.HTTP != nil {
		return a.HTTP
	}
	return &http.Client{Timeout: 30 * time.Second}
}

func (a *ChatGPTAuth) discover(ctx context.Context) oidcEndpoints {
	a.mu.Lock()
	defer a.mu.Unlock()
	if a.endpoints != nil {
		return *a.endpoints
	}
	ep := oidcEndpoints{
		Authorization: a.issuer() + "/api/accounts/authorize",
		Token:         a.issuer() + "/api/accounts/oauth/token",
	}
	req, _ := http.NewRequestWithContext(ctx, http.MethodGet, a.issuer()+"/.well-known/openid-configuration", nil)
	if res, err := a.http().Do(req); err == nil {
		var d oidcEndpoints
		if res.StatusCode == 200 && json.NewDecoder(io.LimitReader(res.Body, 1<<20)).Decode(&d) == nil {
			if d.Authorization != "" {
				ep.Authorization = d.Authorization
			}
			if d.Token != "" {
				ep.Token = d.Token
			}
			ep.Revocation = d.Revocation
		}
		res.Body.Close()
		a.endpoints = &ep
	}
	return ep
}

// LoginSession is an in-progress browser sign-in.
type LoginSession struct {
	AuthorizeURL string
	done         chan error
	cancel       context.CancelFunc
}

// Wait blocks until the sign-in completes, fails, or ctx ends.
func (l *LoginSession) Wait(ctx context.Context) error {
	select {
	case err := <-l.done:
		return err
	case <-ctx.Done():
		l.cancel()
		return ctx.Err()
	}
}

// Cancel aborts the sign-in.
func (l *LoginSession) Cancel() { l.cancel() }

func randomURLSafe(n int) string {
	b := make([]byte, n)
	_, _ = rand.Read(b)
	return base64.RawURLEncoding.EncodeToString(b)
}

// StartLogin begins sign-in for profileID: it listens on 127.0.0.1 (port
// 1455, else an ephemeral port) and returns the URL the user opens in a
// browser tab. The user signs in on OpenAI's page themselves; tokens land in
// the Keychain and the issued client id in agent.json.
func (a *ChatGPTAuth) StartLogin(ctx context.Context, profileID string) (*LoginSession, error) {
	cfg, err := a.Store.Load()
	if err != nil {
		return nil, err
	}
	prof, ok := cfg.Get(profileID)
	if !ok {
		prof = Presets()[1]
		prof.ID = profileID
	}
	if prof.Kind != KindChatGPT {
		return nil, fmt.Errorf("profile %q is not a ChatGPT profile", profileID)
	}
	ln, err := net.Listen("tcp", fmt.Sprintf("127.0.0.1:%d", chatGPTDefaultPort))
	if err != nil {
		if ln, err = net.Listen("tcp", "127.0.0.1:0"); err != nil {
			return nil, err
		}
	}
	redirect := fmt.Sprintf("http://127.0.0.1:%d%s", ln.Addr().(*net.TCPAddr).Port, chatGPTCallbackPath)
	verifier := randomURLSafe(48)
	sum := sha256.Sum256([]byte(verifier))
	state := randomURLSafe(24)
	ep := a.discover(ctx)

	q := url.Values{
		"response_type":         {"code"},
		"redirect_uri":          {redirect},
		"scope":                 {ChatGPTScopes},
		"resource":              {ChatGPTResource},
		"code_challenge":        {base64.RawURLEncoding.EncodeToString(sum[:])},
		"code_challenge_method": {"S256"},
		"state":                 {state},
		"ext_agent_host_id":     {cfg.HostID},
	}
	if prof.ClientID != "" {
		q.Set("client_id", prof.ClientID)
	} else {
		q.Set("client_id", dynamicClientID)
		q.Set("agent_name_hint", agentNameHint)
	}
	authURL := ep.Authorization + "?" + q.Encode()

	lctx, cancel := context.WithTimeout(context.WithoutCancel(ctx), 10*time.Minute)
	sess := &LoginSession{AuthorizeURL: authURL, done: make(chan error, 1), cancel: cancel}
	srv := &http.Server{ReadHeaderTimeout: 10 * time.Second}
	var once sync.Once
	finish := func(err error) { once.Do(func() { sess.done <- err; cancel() }) }
	srv.Handler = http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.URL.Path != chatGPTCallbackPath {
			http.NotFound(w, r)
			return
		}
		qs := r.URL.Query()
		if qs.Get("state") != state {
			http.Error(w, "State mismatch. Close this tab and try signing in again.", http.StatusBadRequest)
			return
		}
		if e := qs.Get("error"); e != "" {
			writePage(w, "Sign-in was cancelled", "You can close this tab and return to Ripple.")
			finish(fmt.Errorf("sign-in failed: %s %s", e, qs.Get("error_description")))
			return
		}
		clientID := prof.ClientID
		if issued := qs.Get("client_id"); issued != "" && issued != dynamicClientID {
			clientID = issued
		}
		err := a.exchange(lctx, ep, prof, clientID, qs.Get("code"), redirect, verifier)
		if err != nil {
			writePage(w, "Sign-in failed", "Return to Ripple and try again.")
		} else {
			writePage(w, "Signed in to ChatGPT", "You can close this tab and return to Ripple.")
		}
		finish(err)
	})
	go func() { _ = srv.Serve(ln) }()
	go func() {
		<-lctx.Done()
		finish(lctx.Err())
		sctx, c := context.WithTimeout(context.Background(), 2*time.Second)
		defer c()
		_ = srv.Shutdown(sctx)
	}()
	return sess, nil
}

func writePage(w http.ResponseWriter, title, body string) {
	w.Header().Set("Content-Type", "text/html; charset=utf-8")
	fmt.Fprintf(w, `<!doctype html><meta charset="utf-8"><title>%s</title><body style="font:16px system-ui;margin:20vh auto;max-width:28rem;text-align:center"><h1 style="font-size:20px">%s</h1><p>%s</p>`, title, title, body)
}

type tokenResponse struct {
	AccessToken  string `json:"access_token"`
	RefreshToken string `json:"refresh_token"`
	IDToken      string `json:"id_token"`
	ExpiresIn    int64  `json:"expires_in"`
	ClientID     string `json:"client_id"`
	Error        string `json:"error"`
	ErrorDesc    string `json:"error_description"`
}

func (a *ChatGPTAuth) tokenRequest(ctx context.Context, ep oidcEndpoints, form url.Values) (tokenResponse, error) {
	req, err := http.NewRequestWithContext(ctx, http.MethodPost, ep.Token, strings.NewReader(form.Encode()))
	if err != nil {
		return tokenResponse{}, err
	}
	req.Header.Set("Content-Type", "application/x-www-form-urlencoded")
	req.Header.Set("Accept", "application/json")
	res, err := a.http().Do(req)
	if err != nil {
		return tokenResponse{}, err
	}
	defer res.Body.Close()
	var tr tokenResponse
	if err := json.NewDecoder(io.LimitReader(res.Body, 1<<20)).Decode(&tr); err != nil {
		return tr, fmt.Errorf("token endpoint returned %d", res.StatusCode)
	}
	if res.StatusCode/100 != 2 || tr.AccessToken == "" {
		if tr.Error == "" {
			tr.Error = res.Status
		}
		return tr, &AuthError{Code: tr.Error, Description: tr.ErrorDesc}
	}
	return tr, nil
}

// AuthError is an OAuth error from the token endpoint.
type AuthError struct{ Code, Description string }

func (e *AuthError) Error() string {
	if e.Description != "" {
		return "ChatGPT sign-in: " + e.Code + ": " + e.Description
	}
	return "ChatGPT sign-in: " + e.Code
}

func (a *ChatGPTAuth) exchange(ctx context.Context, ep oidcEndpoints, prof Profile, clientID, code, redirect, verifier string) error {
	if code == "" {
		return errors.New("sign-in returned no authorization code")
	}
	tr, err := a.tokenRequest(ctx, ep, url.Values{
		"grant_type":    {"authorization_code"},
		"code":          {code},
		"redirect_uri":  {redirect},
		"client_id":     {clientID},
		"code_verifier": {verifier},
		"resource":      {ChatGPTResource},
	})
	if err != nil {
		return err
	}
	if tr.ClientID != "" && tr.ClientID != dynamicClientID {
		clientID = tr.ClientID
	}
	if clientID == dynamicClientID {
		return errors.New("sign-in did not return an issued client id")
	}
	if err := a.Secrets.Set(ctx, prof.ID, credFrom(tr, Credential{})); err != nil {
		return err
	}
	prof.ClientID = clientID
	prof.Account = emailFromIDToken(tr.IDToken)
	_, err = a.Store.Update(func(f *File) error { f.Upsert(prof); return nil })
	return err
}

func credFrom(tr tokenResponse, prev Credential) Credential {
	c := Credential{AccessToken: Token(tr.AccessToken), RefreshToken: Token(tr.RefreshToken)}
	if c.RefreshToken.Empty() {
		c.RefreshToken = prev.RefreshToken
	}
	if tr.ExpiresIn > 0 {
		c.ExpiresAt = time.Now().Add(time.Duration(tr.ExpiresIn) * time.Second).UnixMilli()
	}
	return c
}

// emailFromIDToken reads the (unverified) email claim for display only.
func emailFromIDToken(tok string) string {
	parts := strings.Split(tok, ".")
	if len(parts) < 2 {
		return ""
	}
	raw, err := base64.RawURLEncoding.DecodeString(parts[1])
	if err != nil {
		return ""
	}
	var claims struct {
		Email string `json:"email"`
	}
	_ = json.Unmarshal(raw, &claims)
	return claims.Email
}

// AccessToken returns a valid access token, refreshing (serialized per
// profile, rotating the refresh token) when it expires within 2 minutes.
func (a *ChatGPTAuth) AccessToken(ctx context.Context, prof Profile, force bool) (string, error) {
	m, _ := a.refreshMu.LoadOrStore(prof.ID, &sync.Mutex{})
	mu := m.(*sync.Mutex)
	mu.Lock()
	defer mu.Unlock()
	cred, err := a.Secrets.Get(ctx, prof.ID)
	if errors.Is(err, ErrNoCredential) {
		return "", errors.New("not signed in to ChatGPT")
	}
	if err != nil {
		return "", err
	}
	if !force && !cred.AccessToken.Empty() && (cred.ExpiresAt == 0 || time.Now().Add(2*time.Minute).UnixMilli() < cred.ExpiresAt) {
		return cred.AccessToken.Reveal(), nil
	}
	if cred.RefreshToken.Empty() || prof.ClientID == "" {
		return "", errors.New("ChatGPT session expired; sign in again")
	}
	tr, err := a.tokenRequest(ctx, a.discover(ctx), url.Values{
		"grant_type":    {"refresh_token"},
		"client_id":     {prof.ClientID},
		"refresh_token": {cred.RefreshToken.Reveal()},
		"resource":      {ChatGPTResource},
	})
	if err != nil {
		var ae *AuthError
		if errors.As(err, &ae) && ae.Code == "invalid_grant" {
			_ = a.Secrets.Delete(ctx, prof.ID)
			return "", errors.New("ChatGPT session expired or was revoked; sign in again")
		}
		return "", err
	}
	next := credFrom(tr, cred)
	if err := a.Secrets.Set(ctx, prof.ID, next); err != nil {
		return "", err
	}
	return next.AccessToken.Reveal(), nil
}

// Logout revokes the refresh token (best effort) and forgets the tokens.
// The issued client id is kept so a later sign-in reuses the registration.
func (a *ChatGPTAuth) Logout(ctx context.Context, prof Profile) error {
	cred, err := a.Secrets.Get(ctx, prof.ID)
	if err == nil && !cred.RefreshToken.Empty() {
		if ep := a.discover(ctx); ep.Revocation != "" {
			form := url.Values{"token": {cred.RefreshToken.Reveal()}, "token_type_hint": {"refresh_token"}, "client_id": {prof.ClientID}}
			if req, err := http.NewRequestWithContext(ctx, http.MethodPost, ep.Revocation, strings.NewReader(form.Encode())); err == nil {
				req.Header.Set("Content-Type", "application/x-www-form-urlencoded")
				if res, err := a.http().Do(req); err == nil {
					res.Body.Close()
				}
			}
		}
	}
	return a.Secrets.Delete(ctx, prof.ID)
}
