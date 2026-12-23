// Package vault is the Blink Vault protection layer. Chromium's native
// PasswordStore (Login Data + OS Keychain) is the only credential store; Blink
// persists nothing but non-secret access policies in ~/.ripple/blink-policies.json.
//
// Invariants enforced here:
//   - secrets are never written to disk, logged, or JSON-serialized
//     (Secret implements redacting String/GoString/MarshalJSON/LogValue);
//   - blind fill re-verifies activeTab.origin === item.allowedOrigin
//     immediately before CDP injection;
//   - Vault is hard-disabled in Incognito containers.
package vault

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"log/slog"
	"os/exec"
	"strings"
	"sync"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
)

// ItemType classifies a credential.
type ItemType string

const (
	TypeLogin     ItemType = "login"
	TypeCard      ItemType = "card"
	TypeIdentity  ItemType = "identity"
	TypeEnvSecret ItemType = "env_secret"
)

// Valid reports whether t is a known type.
func (t ItemType) Valid() bool {
	switch t {
	case TypeLogin, TypeCard, TypeIdentity, TypeEnvSecret:
		return true
	}
	return false
}

// Secret holds plaintext credential material. It can be decoded from a
// request body but never encoded, printed or logged.
type Secret struct {
	Username   string `json:"username,omitempty"`
	Password   string `json:"password,omitempty"`
	TOTPSecret string `json:"totpSecret,omitempty"`
	Cardholder string `json:"cardholder,omitempty"`
	CardNumber string `json:"cardNumber,omitempty"`
	Expiry     string `json:"expiry,omitempty"`
	CVV        string `json:"cvv,omitempty"`
	Name       string `json:"name,omitempty"`
	Email      string `json:"email,omitempty"`
	Phone      string `json:"phone,omitempty"`
	Address    string `json:"address,omitempty"`
	EnvKey     string `json:"envKey,omitempty"`
	EnvValue   string `json:"envValue,omitempty"`
}

const redacted = "[REDACTED]"

func (Secret) String() string                  { return redacted }
func (Secret) GoString() string                { return redacted }
func (Secret) LogValue() slog.Value            { return slog.StringValue(redacted) }
func (Secret) MarshalJSON() ([]byte, error)    { return []byte(`"` + redacted + `"`), nil }
func (Secret) MarshalText() ([]byte, error)    { return []byte(redacted), nil }
func (s *Secret) UnmarshalJSON(b []byte) error { type raw Secret; return json.Unmarshal(b, (*raw)(s)) }

// Source says where credential metadata came from.
type Source string

const (
	SourcePasswordStore Source = "chromium_password_store"
	SourceAutofill      Source = "chromium_autofill"
	SourceDevMemory     Source = "dev_memory"
)

// CredentialMetadata is the non-secret view of a credential.
type CredentialMetadata struct {
	ID            string   `json:"id"`
	Type          ItemType `json:"type"`
	Label         string   `json:"label"`
	AllowedOrigin string   `json:"allowedOrigin"`
	UsernameHint  string   `json:"usernameHint,omitempty"`
	Source        Source   `json:"source"`
}

// SaveParams are the inputs of Backend.SaveCredential.
type SaveParams struct {
	Type          ItemType
	Label         string
	AllowedOrigin string
	UsernameHint  string
	Secret        Secret
}

// Backend abstracts Chromium's PasswordStore.
type Backend interface {
	ListMetadata(ctx context.Context) ([]CredentialMetadata, error)
	ListForOrigin(ctx context.Context, origin string) ([]CredentialMetadata, error)
	// SecretForBlindFill returns the secret only if the item's origin equals
	// expectedOrigin; (nil, nil) when unknown or mismatched.
	SecretForBlindFill(ctx context.Context, id, expectedOrigin string) (*Secret, error)
	SaveCredential(ctx context.Context, p SaveParams) (CredentialMetadata, error)
	RemoveCredential(ctx context.Context, id string) (bool, error)
}

// SecretFetcher is the RippleLocalBridge hook that decrypts a secret inside
// the browser process.
type SecretFetcher func(ctx context.Context, id, origin string) (*Secret, error)

// LoginDataBackend reads metadata from Chromium's `Login Data` SQLite DB via
// the sqlite3 CLI in immutable read-only mode (never locks the browser DB) and
// delegates decryption/writes to the browser through BridgeFetch.
type LoginDataBackend struct {
	LoginDataPath string
	BridgeFetch   SecretFetcher
}

// NewLoginDataBackend returns a backend over the given Login Data path.
func NewLoginDataBackend(path string, fetch SecretFetcher) *LoginDataBackend {
	return &LoginDataBackend{LoginDataPath: path, BridgeFetch: fetch}
}

const loginDataSQL = `
      SELECT id, origin_url AS originUrl, signon_realm AS signonRealm, username_value AS username
      FROM logins
      WHERE blacklisted_by_user = 0
      ORDER BY date_last_used DESC, date_created DESC
      LIMIT 200;
    `

func (b *LoginDataBackend) ListMetadata(ctx context.Context) ([]CredentialMetadata, error) {
	ctx, cancel := context.WithTimeout(ctx, 5*time.Second)
	defer cancel()
	uri := "file:" + b.LoginDataPath + "?mode=ro&immutable=1"
	out, err := exec.CommandContext(ctx, "sqlite3", "-json", uri, loginDataSQL).Output()
	if err != nil {
		return []CredentialMetadata{}, nil
	}
	trimmed := strings.TrimSpace(string(out))
	if trimmed == "" {
		trimmed = "[]"
	}
	var rows []struct {
		ID          int64  `json:"id"`
		OriginURL   string `json:"originUrl"`
		SignonRealm string `json:"signonRealm"`
		Username    string `json:"username"`
	}
	if err := json.Unmarshal([]byte(trimmed), &rows); err != nil {
		return []CredentialMetadata{}, nil
	}
	list := make([]CredentialMetadata, 0, len(rows))
	for _, r := range rows {
		raw := r.OriginURL
		if raw == "" {
			raw = r.SignonRealm
		}
		origin, err := jsutil.Origin(raw)
		if err != nil {
			origin = raw
		}
		label, err := jsutil.Hostname(origin)
		if err != nil {
			label = origin
		}
		list = append(list, CredentialMetadata{
			ID: fmt.Sprintf("chr_%d", r.ID), Type: TypeLogin, Label: label,
			AllowedOrigin: origin, UsernameHint: r.Username, Source: SourcePasswordStore,
		})
	}
	return list, nil
}

func (b *LoginDataBackend) ListForOrigin(ctx context.Context, origin string) ([]CredentialMetadata, error) {
	normalized, err := jsutil.Origin(origin)
	if err != nil {
		return nil, err
	}
	all, err := b.ListMetadata(ctx)
	if err != nil {
		return nil, err
	}
	out := []CredentialMetadata{}
	for _, m := range all {
		if m.AllowedOrigin == normalized {
			out = append(out, m)
		}
	}
	return out, nil
}

func (b *LoginDataBackend) SecretForBlindFill(ctx context.Context, id, expectedOrigin string) (*Secret, error) {
	if b.BridgeFetch == nil {
		return nil, errors.New("Chromium RippleLocalBridge secret provider is not connected; cannot decrypt OSRipplept password outside browser process.")
	}
	return b.BridgeFetch(ctx, id, expectedOrigin)
}

func (b *LoginDataBackend) SaveCredential(context.Context, SaveParams) (CredentialMetadata, error) {
	return CredentialMetadata{}, errors.New("Saving new credentials requires an active Chromium PasswordStore / RippleLocalBridge session.")
}

func (b *LoginDataBackend) RemoveCredential(context.Context, string) (bool, error) {
	return false, errors.New("Deleting credentials requires an active Chromium PasswordStore / RippleLocalBridge session.")
}

// MemoryBackend is an ephemeral in-process backend for dev previews and
// tests. Nothing is persisted.
type MemoryBackend struct {
	mu      sync.Mutex
	order   []string
	entries map[string]memEntry
}

type memEntry struct {
	meta   CredentialMetadata
	secret Secret
}

// NewMemoryBackend returns an empty in-memory backend.
func NewMemoryBackend() *MemoryBackend {
	return &MemoryBackend{entries: map[string]memEntry{}}
}

func (b *MemoryBackend) ListMetadata(context.Context) ([]CredentialMetadata, error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	out := make([]CredentialMetadata, 0, len(b.order))
	for _, id := range b.order {
		out = append(out, b.entries[id].meta)
	}
	return out, nil
}

func (b *MemoryBackend) ListForOrigin(_ context.Context, origin string) ([]CredentialMetadata, error) {
	normalized, err := jsutil.Origin(origin)
	if err != nil {
		return nil, err
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	out := []CredentialMetadata{}
	for _, id := range b.order {
		if e := b.entries[id]; e.meta.AllowedOrigin == normalized {
			out = append(out, e.meta)
		}
	}
	return out, nil
}

func (b *MemoryBackend) SecretForBlindFill(_ context.Context, id, expectedOrigin string) (*Secret, error) {
	normalized, err := jsutil.Origin(expectedOrigin)
	if err != nil {
		return nil, err
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	e, ok := b.entries[id]
	if !ok || e.meta.AllowedOrigin != normalized {
		return nil, nil
	}
	s := e.secret
	return &s, nil
}

func (b *MemoryBackend) SaveCredential(_ context.Context, p SaveParams) (CredentialMetadata, error) {
	origin, err := jsutil.Origin(p.AllowedOrigin)
	if err != nil {
		return CredentialMetadata{}, err
	}
	hint := p.UsernameHint
	if hint == "" {
		hint = p.Secret.Username
	}
	meta := CredentialMetadata{
		ID: jsutil.ShortID("chr_", 8), Type: p.Type, Label: p.Label,
		AllowedOrigin: origin, UsernameHint: hint, Source: SourceDevMemory,
	}
	b.mu.Lock()
	b.order = append(b.order, meta.ID)
	b.entries[meta.ID] = memEntry{meta: meta, secret: p.Secret}
	b.mu.Unlock()
	return meta, nil
}

func (b *MemoryBackend) RemoveCredential(_ context.Context, id string) (bool, error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	if _, ok := b.entries[id]; !ok {
		return false, nil
	}
	delete(b.entries, id)
	for i, x := range b.order {
		if x == id {
			b.order = append(b.order[:i], b.order[i+1:]...)
			break
		}
	}
	return true, nil
}
