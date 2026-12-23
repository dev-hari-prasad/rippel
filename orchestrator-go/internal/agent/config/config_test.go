package config

import (
	"context"
	"crypto/sha256"
	"encoding/base64"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"net/http/httptest"
	"net/url"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"testing"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
)

// fakeOpenAI is an OAuth issuer + Responses endpoint.
type fakeOpenAI struct {
	*httptest.Server
	mu         sync.Mutex
	challenge  string
	refreshes  int
	revoked    []string
	lastBearer string
	authorize  url.Values
}

func newFakeOpenAI(t *testing.T) *fakeOpenAI {
	f := &fakeOpenAI{}
	mux := http.NewServeMux()
	mux.HandleFunc("/.well-known/openid-configuration", func(w http.ResponseWriter, r *http.Request) {
		json.NewEncoder(w).Encode(map[string]string{
			"authorization_endpoint": f.URL + "/authorize", "token_endpoint": f.URL + "/token", "revocation_endpoint": f.URL + "/revoke"})
	})
	mux.HandleFunc("/authorize", func(w http.ResponseWriter, r *http.Request) {
		q := r.URL.Query()
		f.mu.Lock()
		f.authorize, f.challenge = q, q.Get("code_challenge")
		f.mu.Unlock()
		cb := q.Get("redirect_uri") + "?code=CODE1&state=" + url.QueryEscape(q.Get("state")) + "&client_id=oaiapp_123"
		http.Redirect(w, r, cb, http.StatusFound)
	})
	mux.HandleFunc("/token", func(w http.ResponseWriter, r *http.Request) {
		_ = r.ParseForm()
		f.mu.Lock()
		defer f.mu.Unlock()
		if r.Form.Get("resource") != ChatGPTResource {
			http.Error(w, `{"error":"invalid_target"}`, 400)
			return
		}
		switch r.Form.Get("grant_type") {
		case "authorization_code":
			sum := sha256.Sum256([]byte(r.Form.Get("code_verifier")))
			if base64.RawURLEncoding.EncodeToString(sum[:]) != f.challenge || r.Form.Get("code") != "CODE1" || r.Form.Get("client_id") != "oaiapp_123" {
				w.WriteHeader(400)
				json.NewEncoder(w).Encode(map[string]string{"error": "invalid_grant"})
				return
			}
			claims := base64.RawURLEncoding.EncodeToString([]byte(`{"email":"dev@example.test"}`))
			json.NewEncoder(w).Encode(map[string]any{"access_token": "AT0", "refresh_token": "RT0", "expires_in": 3600, "id_token": "h." + claims + ".s"})
		case "refresh_token":
			want := fmt.Sprintf("RT%d", f.refreshes)
			if r.Form.Get("refresh_token") != want || r.Form.Get("scope") != "" {
				w.WriteHeader(400)
				json.NewEncoder(w).Encode(map[string]string{"error": "invalid_grant"})
				return
			}
			f.refreshes++
			json.NewEncoder(w).Encode(map[string]any{"access_token": fmt.Sprintf("AT%d", f.refreshes), "refresh_token": fmt.Sprintf("RT%d", f.refreshes), "expires_in": 3600})
		}
	})
	mux.HandleFunc("/revoke", func(w http.ResponseWriter, r *http.Request) {
		_ = r.ParseForm()
		f.mu.Lock()
		f.revoked = append(f.revoked, r.Form.Get("token"))
		f.mu.Unlock()
	})
	mux.HandleFunc("/v1/responses", func(w http.ResponseWriter, r *http.Request) {
		f.mu.Lock()
		f.lastBearer = r.Header.Get("Authorization")
		f.mu.Unlock()
		w.Header().Set("Content-Type", "text/event-stream")
		io.WriteString(w, "data: {\"type\":\"response.output_text.delta\",\"delta\":\"hi\"}\n\ndata: {\"type\":\"response.completed\",\"response\":{}}\n\n")
	})
	f.Server = httptest.NewServer(mux)
	t.Cleanup(f.Close)
	return f
}

func newBackend(t *testing.T, issuer string) (*Backend, *MemorySecrets) {
	t.Helper()
	sec := &MemorySecrets{}
	b := NewBackend(NewStore(filepath.Join(t.TempDir(), "agent.json")), sec)
	b.ChatGPT.Issuer = issuer
	return b, sec
}

func TestChatGPTLoginRefreshLogout(t *testing.T) {
	f := newFakeOpenAI(t)
	b, sec := newBackend(t, f.URL)
	ctx := context.Background()

	sess, err := b.ChatGPT.StartLogin(ctx, "chatgpt")
	if err != nil {
		t.Fatal(err)
	}
	if !strings.HasPrefix(sess.AuthorizeURL, f.URL+"/authorize?") {
		t.Fatalf("authorize url %s", sess.AuthorizeURL)
	}
	// The user's browser follows the authorize redirect to our loopback callback.
	res, err := http.Get(sess.AuthorizeURL)
	if err != nil {
		t.Fatal(err)
	}
	page, _ := io.ReadAll(res.Body)
	res.Body.Close()
	if err := sess.Wait(ctx); err != nil {
		t.Fatalf("login: %v (page %s)", err, page)
	}
	q := f.authorize
	if q.Get("client_id") != dynamicClientID || q.Get("agent_name_hint") != "Ripple" || q.Get("code_challenge_method") != "S256" ||
		q.Get("scope") != ChatGPTScopes || q.Get("resource") != ChatGPTResource || q.Get("ext_agent_host_id") == "" ||
		!strings.HasPrefix(q.Get("redirect_uri"), "http://127.0.0.1:") {
		t.Fatalf("authorize params %v", q)
	}

	cfg, _ := b.Store.Load()
	prof, ok := cfg.Get("chatgpt")
	if !ok || prof.ClientID != "oaiapp_123" || prof.Account != "dev@example.test" || prof.Wire != WireResponses {
		t.Fatalf("profile %+v", prof)
	}
	raw, _ := os.ReadFile(b.Store.path)
	if strings.Contains(string(raw), "AT0") || strings.Contains(string(raw), "RT0") {
		t.Fatal("tokens must never be written to agent.json")
	}
	if fi, _ := os.Stat(b.Store.path); fi.Mode().Perm() != 0o600 {
		t.Fatalf("agent.json mode %v", fi.Mode())
	}

	// Re-sign-in reuses the issued client id and host id.
	sess2, err := b.ChatGPT.StartLogin(ctx, "chatgpt")
	if err != nil {
		t.Fatal(err)
	}
	u, _ := url.Parse(sess2.AuthorizeURL)
	if u.Query().Get("client_id") != "oaiapp_123" || u.Query().Get("agent_name_hint") != "" || u.Query().Get("ext_agent_host_id") != q.Get("ext_agent_host_id") {
		t.Fatalf("re-sign-in params %v", u.Query())
	}
	sess2.Cancel()

	// Model call goes to the Responses endpoint with the access token.
	prof.BaseURL = f.URL + "/v1"
	b.Store.Update(func(fl *File) error { fl.Upsert(prof); fl.Default = "chatgpt"; return nil })
	client, info, err := b.Resolve(ctx, "")
	if err != nil {
		t.Fatal(err)
	}
	if _, ok := client.(*llm.ResponsesClient); !ok || info.Model != "gpt-5.5" {
		t.Fatalf("client %T model %q", client, info.Model)
	}
	if _, err := client.Stream(ctx, llm.Request{Model: info.Model}, func(llm.Event) {}); err != nil || f.lastBearer != "Bearer AT0" {
		t.Fatalf("stream err=%v bearer=%q", err, f.lastBearer)
	}

	// Expired token → serialized refresh with rotation (concurrent callers).
	cred, _ := sec.Get(ctx, "chatgpt")
	cred.ExpiresAt = time.Now().UnixMilli()
	sec.Set(ctx, "chatgpt", cred)
	var wg sync.WaitGroup
	toks := make([]string, 5)
	for i := range toks {
		wg.Add(1)
		go func() { defer wg.Done(); toks[i], _ = b.ChatGPT.AccessToken(ctx, prof, false) }()
	}
	wg.Wait()
	if f.refreshes != 1 || toks[0] != "AT1" || toks[4] != "AT1" {
		t.Fatalf("refreshes=%d toks=%v", f.refreshes, toks)
	}
	if c, _ := sec.Get(ctx, "chatgpt"); c.RefreshToken.Reveal() != "RT1" {
		t.Fatal("refresh token must rotate")
	}

	// Logout revokes the current refresh token and forgets tokens.
	if err := b.ChatGPT.Logout(ctx, prof); err != nil {
		t.Fatal(err)
	}
	if len(f.revoked) != 1 || f.revoked[0] != "RT1" {
		t.Fatalf("revoked %v", f.revoked)
	}
	if _, _, err := b.Resolve(ctx, ""); err == nil || !strings.Contains(err.Error(), "not signed in") {
		t.Fatalf("after logout: %v", err)
	}
}

func TestResolveProfilesAndModels(t *testing.T) {
	b, sec := newBackend(t, "http://unused.test")
	ctx := context.Background()
	if _, _, err := b.Resolve(ctx, ""); err == nil || !strings.Contains(err.Error(), "Ripple account") {
		t.Fatalf("ripple without token: %v", err)
	}
	sec.Set(ctx, "ripple", Credential{AccessToken: "rip"})
	c, info, err := b.Resolve(ctx, "")
	if err != nil || info.Model != "ripple-auto" {
		t.Fatal(err, info)
	}
	if _, ok := c.(*llm.ChatClient); !ok {
		t.Fatalf("ripple wire %T", c)
	}
	b.Store.Update(func(f *File) error {
		f.Upsert(Profile{ID: "local", Kind: KindCompat, BaseURL: "http://127.0.0.1:11434/v1", Wire: WireChat, Model: "qwen3"})
		return nil
	})
	if _, info, err := b.Resolve(ctx, "local/llama4"); err != nil || info.Model != "llama4" {
		t.Fatalf("profile/model: %v %v", info, err)
	}
	if _, info, err := b.Resolve(ctx, "local"); err != nil || info.Model != "qwen3" {
		t.Fatalf("profile id: %v %v", info, err)
	}
	if _, info, _ := b.Resolve(ctx, "gpt-x"); info.Model != "gpt-x" {
		t.Fatalf("bare model on default profile: %v", info)
	}
	if st := b.Status(ctx); !st.Authenticated || st.Detail != "Using Ripple" {
		t.Fatalf("status %+v", st)
	}
}

func TestHandlerNeverLeaksSecrets(t *testing.T) {
	b, sec := newBackend(t, "http://unused.test")
	h := &Handler{B: b}
	do := func(method, path, body string) (int, string) {
		rec := httptest.NewRecorder()
		h.ServeHTTP(rec, httptest.NewRequest(method, path, strings.NewReader(body)))
		return rec.Code, rec.Body.String()
	}
	code, body := do("POST", "/agent/profiles", `{"id":"oc","kind":"openai-compatible","baseUrl":"https://example.test/v1","model":"m","apiKey":"sk-supersecret"}`)
	if code != 200 || strings.Contains(body, "supersecret") || !strings.Contains(body, `"configured":true`) {
		t.Fatalf("%d %s", code, body)
	}
	if c, _ := sec.Get(context.Background(), "oc"); c.APIKey.Reveal() != "sk-supersecret" {
		t.Fatal("key not stored in secrets")
	}
	if raw, _ := os.ReadFile(b.Store.path); strings.Contains(string(raw), "supersecret") {
		t.Fatal("key written to agent.json")
	}
	if fmt.Sprint(Credential{APIKey: "sk-x"}) == "" || strings.Contains(fmt.Sprintf("%v %+v", Credential{APIKey: "sk-x"}, Token("sk-x")), "sk-x") {
		t.Fatal("tokens must redact when printed")
	}
	for _, c := range []struct{ m, p, b string }{
		{"POST", "/agent/profiles", `{"id":"Bad ID","kind":"openai-compatible","baseUrl":"x"}`},
		{"POST", "/agent/profiles", `{"id":"x","kind":"anthropic"}`},
		{"POST", "/agent/profiles", `{"id":"g","kind":"chatgpt","apiKey":"k"}`},
		{"PATCH", "/agent/settings", `{"approval":"yolo"}`},
	} {
		if code, body := do(c.m, c.p, c.b); code != 400 {
			t.Fatalf("%s %s %s → %d %s", c.m, c.p, c.b, code, body)
		}
	}
	if code, _ := do("POST", "/agent/profiles/oc/default", ""); code != 200 {
		t.Fatal(code)
	}
	if code, body := do("PATCH", "/agent/settings", `{"approval":"ask-all"}`); code != 200 || !strings.Contains(body, `"approval":"ask-all"`) || !strings.Contains(body, `"default":"oc"`) {
		t.Fatal(code, body)
	}
	if code, _ := do("DELETE", "/agent/profiles/oc", ""); code != 200 {
		t.Fatal(code)
	}
	if _, err := sec.Get(context.Background(), "oc"); err != ErrNoCredential {
		t.Fatal("secret must be deleted with the profile")
	}
	if code, _ := do("GET", "/agent/nope", ""); code != 404 {
		t.Fatal(code)
	}
}

func TestKeychainRoundTrip(t *testing.T) {
	if os.Getenv("RIPPLE_TEST_KEYCHAIN") != "1" {
		t.Skip("set RIPPLE_TEST_KEYCHAIN=1 to exercise the macOS login keychain")
	}
	k := Keychain{Service: "Ripple Agent Test"}
	ctx := context.Background()
	defer k.Delete(ctx, "test-profile")
	want := Credential{APIKey: `sk-"quoted" key`, RefreshToken: "r", ExpiresAt: 42}
	if err := k.Set(ctx, "test-profile", want); err != nil {
		t.Fatal(err)
	}
	got, err := k.Get(ctx, "test-profile")
	if err != nil || got != want {
		t.Fatalf("got %+v err %v", got, err)
	}
	if err := k.Delete(ctx, "test-profile"); err != nil {
		t.Fatal(err)
	}
	if _, err := k.Get(ctx, "test-profile"); err != ErrNoCredential {
		t.Fatalf("after delete: %v", err)
	}
}

func TestPresetsPatchModelsTestAndSettings(t *testing.T) {
	// Fake OpenAI-compatible server for /models and /chat/completions.
	var lastAuth, lastReferer string
	var callCount int
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		lastAuth = r.Header.Get("Authorization")
		lastReferer = r.Header.Get("HTTP-Referer")
		switch r.URL.Path {
		case "/v1/models":
			w.Header().Set("Content-Type", "application/json")
			_, _ = io.WriteString(w, `{"data":[{"id":"z-model"},{"id":"a-model"},{"id":"z-model"}]}`)
		case "/v1/chat/completions":
			callCount++
			if r.Header.Get("X-Fail") == "1" {
				w.WriteHeader(401)
				_, _ = io.WriteString(w, `{"error":{"message":"invalid key sk-secret-9999"}}`)
				return
			}
			w.Header().Set("Content-Type", "text/event-stream")
			_, _ = io.WriteString(w, "data: {\"choices\":[{\"delta\":{\"content\":\"ok\"},\"finish_reason\":\"stop\"}]}\n\ndata: [DONE]\n\n")
		default:
			http.NotFound(w, r)
		}
	}))
	defer srv.Close()

	b, sec := newBackend(t, "http://unused.test")
	h := &Handler{B: b}
	do := func(method, path, body string) (int, string) {
		rec := httptest.NewRecorder()
		h.ServeHTTP(rec, httptest.NewRequest(method, path, strings.NewReader(body)))
		return rec.Code, rec.Body.String()
	}

	// 1. GET /agent/presets includes all expected presets.
	code, body := do("GET", "/agent/presets", "")
	if code != 200 {
		t.Fatalf("GET /agent/presets -> %d %s", code, body)
	}
	for _, id := range []string{"openai", "openrouter", "groq", "together", "deepseek", "mistral", "gemini", "xai", "ollama", "lmstudio", "ripple", "chatgpt", "opencode-go", "custom"} {
		if !strings.Contains(body, `"`+id+`"`) {
			t.Fatalf("missing preset %q in %s", id, body)
		}
	}

	// 2. Create profile, then PATCH it with key, headers, temperature, maxOutputTokens.
	code, body = do("POST", "/agent/profiles", `{"id":"or","kind":"openai-compatible","baseUrl":"`+srv.URL+`/v1","model":"a-model","apiKey":"sk-secret-9999"}`)
	if code != 200 || !strings.Contains(body, `"hasKey":true`) || !strings.Contains(body, `"keyHint":"…9999"`) || strings.Contains(body, "sk-secret-9999") {
		t.Fatalf("POST profile -> %d %s", code, body)
	}
	code, body = do("PATCH", "/agent/profiles/or", `{"label":"My OpenRouter","temperature":0.4,"maxOutputTokens":2048,"headers":{"HTTP-Referer":"https://ripple.dev","X-Title":"Ripple"}}`)
	if code != 200 || !strings.Contains(body, `"label":"My OpenRouter"`) || !strings.Contains(body, `"maxOutputTokens":2048`) {
		t.Fatalf("PATCH profile -> %d %s", code, body)
	}

	// 3. GET /agent/profiles/or/models sends key + custom headers and sorts IDs.
	code, body = do("GET", "/agent/profiles/or/models", "")
	if code != 200 || body != "{\"models\":[\"a-model\",\"z-model\"]}\n" {
		t.Fatalf("GET models -> %d %q", code, body)
	}
	if lastAuth != "Bearer sk-secret-9999" || lastReferer != "https://ripple.dev" {
		t.Fatalf("headers auth=%q referer=%q", lastAuth, lastReferer)
	}

	// 4. POST /agent/profiles/or/test succeeds, and scrubs key on error.
	code, body = do("POST", "/agent/profiles/or/test", `{}`)
	if code != 200 || !strings.Contains(body, `"ok":true`) || callCount != 1 {
		t.Fatalf("POST test -> %d %s", code, body)
	}
	_, _ = do("PATCH", "/agent/profiles/or", `{"headers":{"X-Fail":"1"}}`)
	code, body = do("POST", "/agent/profiles/or/test", `{}`)
	if code != 200 || !strings.Contains(body, `"ok":false`) || strings.Contains(body, "sk-secret-9999") || !strings.Contains(body, "[REDACTED]") {
		t.Fatalf("POST test fail must scrub key -> %d %s", code, body)
	}

	// 5. Remove key via PATCH with empty apiKey.
	code, body = do("PATCH", "/agent/profiles/or", `{"apiKey":""}`)
	if code != 200 || !strings.Contains(body, `"hasKey":false`) {
		t.Fatalf("PATCH remove key -> %d %s", code, body)
	}
	if _, err := sec.Get(context.Background(), "or"); err != ErrNoCredential {
		t.Fatalf("expected key deleted, got %v", err)
	}

	// 6. PATCH /agent/settings updates maxSteps, webFetchEnabled, parallelTools, customInstructions.
	code, body = do("PATCH", "/agent/settings", `{"approval":"auto","maxSteps":50,"webFetchEnabled":false,"parallelTools":false,"customInstructions":"Be terse."}`)
	if code != 200 || !strings.Contains(body, `"maxSteps":50`) || !strings.Contains(body, `"webFetchEnabled":false`) || !strings.Contains(body, `"parallelTools":false`) || !strings.Contains(body, `"customInstructions":"Be terse."`) {
		t.Fatalf("PATCH settings -> %d %s", code, body)
	}
	if code, _ := do("PATCH", "/agent/settings", `{"maxSteps":9999}`); code != 400 {
		t.Fatalf("expected 400 for invalid maxSteps, got %d", code)
	}
}
