package config

import (
	"bytes"
	"context"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"os/exec"
	"strings"
	"sync"
	"time"

	"log/slog"
)

// Token is a secret string that never prints, logs or marshals in clear.
type Token string

func (Token) String() string               { return "[REDACTED]" }
func (Token) GoString() string             { return "[REDACTED]" }
func (Token) LogValue() slog.Value         { return slog.StringValue("[REDACTED]") }
func (Token) MarshalJSON() ([]byte, error) { return []byte(`"[REDACTED]"`), nil }
func (Token) MarshalText() ([]byte, error) { return []byte("[REDACTED]"), nil }

// Reveal returns the plaintext; call only at the point of use.
func (t Token) Reveal() string { return string(t) }

// Empty reports whether the token is unset.
func (t Token) Empty() bool { return t == "" }

// Credential is the secret material for one profile.
type Credential struct {
	APIKey       Token `json:"apiKey,omitempty"`
	AccessToken  Token `json:"accessToken,omitempty"`
	RefreshToken Token `json:"refreshToken,omitempty"`
	ExpiresAt    int64 `json:"expiresAt,omitempty"` // unix ms
}

// wire form: Token redacts on Marshal, so serialize explicitly.
type credWire struct {
	APIKey       string `json:"k,omitempty"`
	AccessToken  string `json:"a,omitempty"`
	RefreshToken string `json:"r,omitempty"`
	ExpiresAt    int64  `json:"e,omitempty"`
}

func (c Credential) encode() ([]byte, error) {
	return json.Marshal(credWire{c.APIKey.Reveal(), c.AccessToken.Reveal(), c.RefreshToken.Reveal(), c.ExpiresAt})
}

func decodeCredential(b []byte) (Credential, error) {
	var w credWire
	if err := json.Unmarshal(b, &w); err != nil {
		return Credential{}, err
	}
	return Credential{Token(w.APIKey), Token(w.AccessToken), Token(w.RefreshToken), w.ExpiresAt}, nil
}

// Empty reports whether nothing is stored.
func (c Credential) Empty() bool {
	return c.APIKey.Empty() && c.AccessToken.Empty() && c.RefreshToken.Empty()
}

// ErrNoCredential means a profile has no stored secret.
var ErrNoCredential = errors.New("no credential stored")

// Secrets stores credentials per profile id.
type Secrets interface {
	Get(ctx context.Context, profileID string) (Credential, error)
	Set(ctx context.Context, profileID string, c Credential) error
	Delete(ctx context.Context, profileID string) error
}

// Keychain stores credentials as generic passwords in the login keychain via
// /usr/bin/security. Writes go through `security -i` on stdin with a hex
// payload (-X), so the secret never appears in argv or `ps`.
type Keychain struct {
	Service string // default "Ripple Agent"
}

func (k Keychain) service() string {
	if k.Service == "" {
		return "Ripple Agent"
	}
	return k.Service
}

func (k Keychain) run(ctx context.Context, args ...string) ([]byte, error) {
	return k.runStdin(ctx, "", args...)
}

func (k Keychain) runStdin(ctx context.Context, stdin string, args ...string) ([]byte, error) {
	ctx, cancel := context.WithTimeout(ctx, 15*time.Second)
	defer cancel()
	var out, errb bytes.Buffer
	cmd := exec.CommandContext(ctx, "/usr/bin/security", args...)
	cmd.Stdout, cmd.Stderr = &out, &errb
	if stdin != "" {
		cmd.Stdin = strings.NewReader(stdin)
	}
	err := cmd.Run()
	var ee *exec.ExitError
	if errors.As(err, &ee) && ee.ExitCode() == 44 { // errSecItemNotFound
		return nil, ErrNoCredential
	}
	if err != nil {
		return nil, fmt.Errorf("keychain: %s", strings.TrimSpace(errb.String()))
	}
	return out.Bytes(), nil
}

func (k Keychain) Get(ctx context.Context, id string) (Credential, error) {
	out, err := k.run(ctx, "find-generic-password", "-s", k.service(), "-a", id, "-w")
	if err != nil {
		return Credential{}, err
	}
	return decodeCredential(bytes.TrimSpace(out))
}

func (k Keychain) Set(ctx context.Context, id string, c Credential) error {
	b, err := c.encode()
	if err != nil {
		return err
	}
	if !idRe.MatchString(id) {
		return fmt.Errorf("invalid profile id %q", id)
	}
	line := fmt.Sprintf("add-generic-password -U -s %q -a %q -l %q -X %s\n", k.service(), id, k.service()+" ("+id+")", hex.EncodeToString(b))
	out, err := k.runStdin(ctx, line, "-i")
	if err == nil && bytes.Contains(out, []byte("error")) {
		return fmt.Errorf("keychain: %s", strings.TrimSpace(string(out)))
	}
	return err
}

func (k Keychain) Delete(ctx context.Context, id string) error {
	_, err := k.run(ctx, "delete-generic-password", "-s", k.service(), "-a", id)
	if errors.Is(err, ErrNoCredential) {
		return nil
	}
	return err
}

// MemorySecrets is an in-memory store for tests and non-macOS dev runs.
type MemorySecrets struct {
	mu sync.Mutex
	m  map[string][]byte
}

func (s *MemorySecrets) Get(_ context.Context, id string) (Credential, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	b, ok := s.m[id]
	if !ok {
		return Credential{}, ErrNoCredential
	}
	return decodeCredential(b)
}

func (s *MemorySecrets) Set(_ context.Context, id string, c Credential) error {
	b, err := c.encode()
	if err != nil {
		return err
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.m == nil {
		s.m = map[string][]byte{}
	}
	s.m[id] = b
	return nil
}

func (s *MemorySecrets) Delete(_ context.Context, id string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	delete(s.m, id)
	return nil
}
