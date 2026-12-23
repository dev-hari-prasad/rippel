package vault

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io/fs"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"sync"
	"time"
)

// Policy controls agent access to a credential.
type Policy string

const (
	PolicyAlwaysAllow  Policy = "always_allow"
	PolicyAskEveryTime Policy = "ask_every_time"
	PolicyNever        Policy = "never"
)

// Valid reports whether p is a known policy.
func (p Policy) Valid() bool {
	return p == PolicyAlwaysAllow || p == PolicyAskEveryTime || p == PolicyNever
}

// ItemMetadata is credential metadata plus its Blink policy.
type ItemMetadata struct {
	CredentialMetadata
	Policy Policy `json:"policy"`
}

// ErrLocked is returned when an operation needs an unlocked vault.
var ErrLocked = errors.New("Blink Vault is locked")

// Biometric verifies the device owner.
type Biometric interface {
	Verify(ctx context.Context, reason string) bool
}

// LocalBiometric prompts Touch ID via LocalAuthentication when running on
// macOS with RIPPLE_REQUIRE_TOUCH_ID=1; otherwise it allows.
type LocalBiometric struct{}

func (LocalBiometric) Verify(ctx context.Context, reason string) bool {
	if runtime.GOOS != "darwin" || os.Getenv("RIPPLE_REQUIRE_TOUCH_ID") != "1" {
		return true
	}
	quoted, _ := json.Marshal(reason)
	script := `import LocalAuthentication; let ctx = LAContext(); var err: NSError?; guard ctx.canEvaluatePolicy(.deviceOwnerAuthentication, error: &err) else { exit(1) }; let sem = DispatchSemaphore(value: 0); var ok = false; ctx.evaluatePolicy(.deviceOwnerAuthentication, localizedReason: ` +
		string(quoted) + `) { success, _ in ok = success; sem.signal() }; sem.wait(); exit(ok ? 0 : 1)`
	return exec.CommandContext(ctx, "swift", "-e", script).Run() == nil
}

// StoreOptions configures a Store.
type StoreOptions struct {
	PolicyPath string        // default ~/.ripple/blink-policies.json
	Backend    Backend       // default in-memory
	Biometric  Biometric     // default LocalBiometric
	SessionTTL time.Duration // default 15m
	Now        func() time.Time
}

// Store is the Blink policy & protection layer. It persists only
// {itemId: policy} pairs (mode 0600) and never secrets.
type Store struct {
	policyPath string
	backend    Backend
	biometric  Biometric
	ttl        time.Duration
	now        func() time.Time

	mu             sync.Mutex
	policies       map[string]Policy
	policiesLoaded bool
	unlockedUntil  time.Time
}

// NewStore builds a Store.
func NewStore(o StoreOptions) *Store {
	if o.PolicyPath == "" {
		home, _ := os.UserHomeDir()
		o.PolicyPath = filepath.Join(home, ".ripple", "blink-policies.json")
	}
	if o.Backend == nil {
		o.Backend = NewMemoryBackend()
	}
	if o.Biometric == nil {
		o.Biometric = LocalBiometric{}
	}
	if o.SessionTTL <= 0 {
		o.SessionTTL = 15 * time.Minute
	}
	if o.Now == nil {
		o.Now = time.Now
	}
	return &Store{
		policyPath: o.PolicyPath, backend: o.Backend, biometric: o.Biometric,
		ttl: o.SessionTTL, now: o.Now, policies: map[string]Policy{},
	}
}

// IsUnlocked reports whether the unlock session is still valid.
func (s *Store) IsUnlocked() bool {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.now().Before(s.unlockedUntil)
}

// Unlock verifies biometrics and opens a session of SessionTTL.
func (s *Store) Unlock(ctx context.Context, reason string) (bool, error) {
	if reason == "" {
		reason = "Unlock Blink Protection Layer"
	}
	if !s.biometric.Verify(ctx, reason) {
		return false, nil
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := s.loadPoliciesLocked(); err != nil {
		return false, err
	}
	s.unlockedUntil = s.now().Add(s.ttl)
	return true, nil
}

// Lock ends the unlock session.
func (s *Store) Lock() {
	s.mu.Lock()
	s.unlockedUntil = time.Time{}
	s.mu.Unlock()
}

func (s *Store) loadPoliciesLocked() error {
	if s.policiesLoaded {
		return nil
	}
	s.policiesLoaded = true
	raw, err := os.ReadFile(s.policyPath)
	if errors.Is(err, fs.ErrNotExist) {
		return nil
	}
	if err != nil {
		return fmt.Errorf("read blink policies: %w", err)
	}
	var parsed map[string]Policy
	if err := json.Unmarshal(raw, &parsed); err != nil {
		return fmt.Errorf("parse blink policies: %w", err)
	}
	for id, p := range parsed {
		s.policies[id] = p
	}
	return nil
}

func (s *Store) savePoliciesLocked() error {
	if err := os.MkdirAll(filepath.Dir(s.policyPath), 0o700); err != nil {
		return fmt.Errorf("create policy dir: %w", err)
	}
	data, err := json.MarshalIndent(s.policies, "", "  ")
	if err != nil {
		return err
	}
	// Write-then-rename so a crash never leaves a truncated policy file.
	tmp := s.policyPath + ".tmp"
	if err := os.WriteFile(tmp, data, 0o600); err != nil {
		return fmt.Errorf("write blink policies: %w", err)
	}
	if err := os.Rename(tmp, s.policyPath); err != nil {
		return fmt.Errorf("commit blink policies: %w", err)
	}
	return os.Chmod(s.policyPath, 0o600)
}

func defaultPolicy(t ItemType) Policy {
	if t == TypeCard {
		return PolicyAskEveryTime
	}
	return PolicyAlwaysAllow
}

func (s *Store) policyForLocked(m CredentialMetadata) Policy {
	if p, ok := s.policies[m.ID]; ok {
		return p
	}
	return defaultPolicy(m.Type)
}

func (s *Store) withPolicies(list []CredentialMetadata) []ItemMetadata {
	s.mu.Lock()
	defer s.mu.Unlock()
	out := make([]ItemMetadata, 0, len(list))
	for _, m := range list {
		out = append(out, ItemMetadata{m, s.policyForLocked(m)})
	}
	return out
}

func (s *Store) ensureLoaded() error {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.loadPoliciesLocked()
}

// AddParams are the inputs of AddItem.
type AddParams struct {
	Type          ItemType
	Label         string
	AllowedOrigin string
	Policy        Policy // "" = type default
	UsernameHint  string
	Secret        Secret
}

// AddItem saves a credential through the backend (unlocking first if needed)
// and records only its policy.
func (s *Store) AddItem(ctx context.Context, p AddParams) (ItemMetadata, error) {
	if !s.IsUnlocked() {
		ok, err := s.Unlock(ctx, "Save credential via Chromium Password Store")
		if err != nil {
			return ItemMetadata{}, err
		}
		if !ok {
			return ItemMetadata{}, ErrLocked
		}
	}
	meta, err := s.backend.SaveCredential(ctx, SaveParams{
		Type: p.Type, Label: p.Label, AllowedOrigin: p.AllowedOrigin,
		UsernameHint: p.UsernameHint, Secret: p.Secret,
	})
	if err != nil {
		return ItemMetadata{}, err
	}
	policy := p.Policy
	if policy == "" {
		policy = defaultPolicy(p.Type)
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	s.policies[meta.ID] = policy
	if err := s.savePoliciesLocked(); err != nil {
		return ItemMetadata{}, err
	}
	return ItemMetadata{meta, policy}, nil
}

// ListForOrigin returns non-"never" items for origin, or nothing when locked.
func (s *Store) ListForOrigin(ctx context.Context, origin string) ([]ItemMetadata, error) {
	if !s.IsUnlocked() {
		return []ItemMetadata{}, nil
	}
	if err := s.ensureLoaded(); err != nil {
		return nil, err
	}
	list, err := s.backend.ListForOrigin(ctx, origin)
	if err != nil {
		return nil, err
	}
	out := []ItemMetadata{}
	for _, it := range s.withPolicies(list) {
		if it.Policy != PolicyNever {
			out = append(out, it)
		}
	}
	return out, nil
}

// ListAllMetadata returns every item, or nothing when locked.
func (s *Store) ListAllMetadata(ctx context.Context) ([]ItemMetadata, error) {
	if !s.IsUnlocked() {
		return []ItemMetadata{}, nil
	}
	if err := s.ensureLoaded(); err != nil {
		return nil, err
	}
	list, err := s.backend.ListMetadata(ctx)
	if err != nil {
		return nil, err
	}
	return s.withPolicies(list), nil
}

func (s *Store) findMeta(ctx context.Context, id string) (*CredentialMetadata, error) {
	all, err := s.backend.ListMetadata(ctx)
	if err != nil {
		return nil, err
	}
	for i := range all {
		if all[i].ID == id {
			return &all[i], nil
		}
	}
	return nil, nil
}

// UpdatePolicy changes an item's policy.
func (s *Store) UpdatePolicy(ctx context.Context, id string, policy Policy) (ItemMetadata, error) {
	if !s.IsUnlocked() {
		return ItemMetadata{}, ErrLocked
	}
	if !policy.Valid() {
		return ItemMetadata{}, fmt.Errorf("invalid policy %q", policy)
	}
	if err := s.ensureLoaded(); err != nil {
		return ItemMetadata{}, err
	}
	meta, err := s.findMeta(ctx, id)
	if err != nil {
		return ItemMetadata{}, err
	}
	if meta == nil {
		return ItemMetadata{}, fmt.Errorf("Credential not found in Chromium Password Store: %s", id)
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	s.policies[id] = policy
	if err := s.savePoliciesLocked(); err != nil {
		return ItemMetadata{}, err
	}
	return ItemMetadata{*meta, policy}, nil
}

// DeleteItem removes a credential and its policy.
func (s *Store) DeleteItem(ctx context.Context, id string) (bool, error) {
	if !s.IsUnlocked() {
		return false, ErrLocked
	}
	deleted, err := s.backend.RemoveCredential(ctx, id)
	if err != nil || !deleted {
		return deleted, err
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	if err := s.loadPoliciesLocked(); err != nil {
		return true, err
	}
	delete(s.policies, id)
	return true, s.savePoliciesLocked()
}

// MetadataByID returns an item's metadata, or nil when locked/unknown.
func (s *Store) MetadataByID(ctx context.Context, id string) (*ItemMetadata, error) {
	if !s.IsUnlocked() {
		return nil, nil
	}
	if err := s.ensureLoaded(); err != nil {
		return nil, err
	}
	meta, err := s.findMeta(ctx, id)
	if err != nil || meta == nil {
		return nil, err
	}
	it := s.withPolicies([]CredentialMetadata{*meta})[0]
	return &it, nil
}

// secretForBlindFill is package-private: only Bridge may pull plaintext.
func (s *Store) secretForBlindFill(ctx context.Context, id, expectedOrigin string) (*Secret, error) {
	if !s.IsUnlocked() {
		return nil, nil
	}
	return s.backend.SecretForBlindFill(ctx, id, expectedOrigin)
}
