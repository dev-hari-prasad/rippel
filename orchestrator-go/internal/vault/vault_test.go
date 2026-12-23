package vault

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"log/slog"
	"os"
	"path/filepath"
	"reflect"
	"strings"
	"sync"
	"testing"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/cdp/cdptest"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/ripplewright"
)

const secretPW = "TopSecretPassword!99"

// vaultMock mirrors VaultMockCdp in vault.test.ts.
type vaultMock struct {
	*cdptest.Mock
	mu        sync.Mutex
	activeURL string
	inserted  []string
}

func newVaultMock() *vaultMock {
	v := &vaultMock{activeURL: "https://staging.example.com/login"}
	v.Mock = cdptest.New(func(c cdptest.Call) any {
		v.mu.Lock()
		defer v.mu.Unlock()
		switch c.Method {
		case "Accessibility.getFullAXTree":
			return map[string]any{"nodes": []any{
				cdptest.AXNode("1", "RootWebArea", "", 0, "2"),
				cdptest.AXNode("2", "textbox", "Password", 42),
			}}
		case "DOMSnapshot.captureSnapshot":
			return map[string]any{"strings": []string{"INPUT", "type", "password"}, "documents": []any{map[string]any{
				"nodes":  map[string]any{"backendNodeId": []int{42}, "nodeName": []int{0}, "attributes": [][]int{{1, 2}}, "isClickable": map[string]any{"index": []int{}}},
				"layout": map[string]any{"nodeIndex": []int{0}, "bounds": [][]float64{{0, 0, 100, 30}}},
			}}}
		case "Runtime.evaluate":
			if c.Params["expression"] == "location.href" {
				return map[string]any{"result": map[string]any{"value": v.activeURL}}
			}
			return map[string]any{"result": map[string]any{"value": map[string]any{"url": v.activeURL, "title": "Login", "webMcpTools": []any{}}}}
		case "Input.insertText":
			v.inserted = append(v.inserted, fmt.Sprint(c.Params["text"]))
		}
		return nil
	})
	return v
}

func (v *vaultMock) setURL(u string) { v.mu.Lock(); v.activeURL = u; v.mu.Unlock() }
func (v *vaultMock) texts() []string {
	v.mu.Lock()
	defer v.mu.Unlock()
	return append([]string(nil), v.inserted...)
}

// Port of "stores only policies on disk (zero passwords), returns metadata only, and fills blindly".
func TestPoliciesOnlyOnDiskAndBlindFill(t *testing.T) {
	ctx := context.Background()
	dir := t.TempDir()
	policyPath := filepath.Join(dir, "blink-policies.json")
	store := NewStore(StoreOptions{PolicyPath: policyPath, Backend: NewMemoryBackend()})

	meta, err := store.AddItem(ctx, AddParams{
		Type: TypeLogin, Label: "Staging Admin", AllowedOrigin: "https://staging.example.com/login",
		Secret: Secret{Username: "alice", Password: secretPW},
	})
	if err != nil {
		t.Fatal(err)
	}
	if meta.AllowedOrigin != "https://staging.example.com" {
		t.Fatalf("origin not normalized: %q", meta.AllowedOrigin)
	}

	raw, _ := os.ReadFile(policyPath)
	if !strings.Contains(string(raw), "always_allow") || strings.Contains(string(raw), secretPW) || strings.Contains(string(raw), "alice") {
		t.Fatalf("policy file must hold policies only: %s", raw)
	}
	if st, _ := os.Stat(policyPath); st.Mode().Perm() != 0o600 {
		t.Fatalf("policy file mode %v", st.Mode().Perm())
	}

	cdp := newVaultMock()
	page := ripplewright.NewPage(ripplewright.Options{CDP: cdp, ArtifactDir: dir, DownloadDir: dir})
	if _, err := page.Snapshot(ctx); err != nil {
		t.Fatal(err)
	}
	bridge := NewBridge(BridgeOptions{Store: store, Page: page})

	list, err := bridge.ListForOrigin(ctx, "https://staging.example.com")
	if err != nil || len(list) != 1 {
		t.Fatalf("list = %v %v", list, err)
	}
	if b, _ := json.Marshal(list); strings.Contains(string(b), secretPW) {
		t.Fatal("metadata leaked secret")
	}

	res, err := bridge.Fill(ctx, "f0:e1", meta.ID, FieldPassword)
	if err != nil {
		t.Fatal(err)
	}
	if !reflect.DeepEqual(res, FillResult{OK: true, FilledFields: []string{"password"}}) {
		t.Fatalf("fill result %+v", res)
	}
	if got := cdp.texts(); !reflect.DeepEqual(got, []string{secretPW}) {
		t.Fatalf("inserted %v", got)
	}
	if b, _ := json.Marshal(res); strings.Contains(string(b), secretPW) {
		t.Fatal("fill result leaked secret")
	}

	// Origin mismatch must block mid-flight redirect theft.
	cdp.setURL("https://evil.example.com/phish")
	if _, err := bridge.Fill(ctx, "f0:e1", meta.ID, FieldPassword); err == nil || !strings.Contains(err.Error(), "Origin mismatch") {
		t.Fatalf("expected origin mismatch, got %v", err)
	}
	if len(cdp.texts()) != 1 {
		t.Fatal("secret was injected despite origin mismatch")
	}
}

// Port of "hard-disables Blink Vault in Incognito containers".
func TestIncognitoHardDisabled(t *testing.T) {
	ctx := context.Background()
	dir := t.TempDir()
	store := NewStore(StoreOptions{PolicyPath: filepath.Join(dir, "p.json"), Backend: NewMemoryBackend()})
	page := ripplewright.NewPage(ripplewright.Options{CDP: newVaultMock(), ArtifactDir: dir, DownloadDir: dir})
	b := NewBridge(BridgeOptions{Store: store, Page: page, IsIncognito: func() bool { return true }})
	if _, err := b.ListForOrigin(ctx, "https://staging.example.com"); !errors.Is(err, ErrIncognito) {
		t.Fatalf("listForOrigin: %v", err)
	}
	if _, err := b.Fill(ctx, "f0:e1", "x", FieldPassword); !errors.Is(err, ErrIncognito) {
		t.Fatalf("fill: %v", err)
	}
	if _, err := b.GenerateAndFillPassword(ctx, "f0:e1", ""); !errors.Is(err, ErrIncognito) {
		t.Fatalf("generate: %v", err)
	}
}

func TestPolicyNeverAndApprovalGates(t *testing.T) {
	ctx := context.Background()
	dir := t.TempDir()
	store := NewStore(StoreOptions{PolicyPath: filepath.Join(dir, "p.json"), Backend: NewMemoryBackend()})
	login, _ := store.AddItem(ctx, AddParams{Type: TypeLogin, Label: "L", AllowedOrigin: "https://staging.example.com", Secret: Secret{Password: "p"}})
	card, _ := store.AddItem(ctx, AddParams{Type: TypeCard, Label: "Visa", AllowedOrigin: "https://staging.example.com", Secret: Secret{CardNumber: "4111111111111111"}})
	if card.Policy != PolicyAskEveryTime {
		t.Fatalf("card default policy %q", card.Policy)
	}

	cdp := newVaultMock()
	page := ripplewright.NewPage(ripplewright.Options{CDP: cdp, ArtifactDir: dir, DownloadDir: dir})
	_, _ = page.Snapshot(ctx)

	noApprover := NewBridge(BridgeOptions{Store: store, Page: page})
	if _, err := noApprover.Fill(ctx, "f0:e1", card.ID, FieldCardNumber); err == nil || !strings.Contains(err.Error(), "no approval handler") {
		t.Fatalf("expected approval error, got %v", err)
	}
	deny := NewBridge(BridgeOptions{Store: store, Page: page, RequestApproval: func(context.Context, ItemMetadata, string) (bool, error) { return false, nil }})
	if _, err := deny.Fill(ctx, "f0:e1", card.ID, FieldCardNumber); err == nil || !strings.Contains(err.Error(), "User denied") {
		t.Fatalf("expected denial, got %v", err)
	}

	if _, err := store.UpdatePolicy(ctx, login.ID, PolicyNever); err != nil {
		t.Fatal(err)
	}
	if list, _ := store.ListForOrigin(ctx, "https://staging.example.com"); len(list) != 1 || list[0].ID != card.ID {
		t.Fatalf("never-policy items must be hidden: %+v", list)
	}
	if _, err := noApprover.Fill(ctx, "f0:e1", login.ID, FieldPassword); err == nil || !strings.Contains(err.Error(), `("never")`) {
		t.Fatalf("expected never-policy denial, got %v", err)
	}
	if len(cdp.texts()) != 0 {
		t.Fatal("nothing should have been injected")
	}
	if _, err := store.UpdatePolicy(ctx, login.ID, Policy("bogus")); err == nil {
		t.Fatal("invalid policy must be rejected")
	}

	store.Lock()
	if items, _ := store.ListAllMetadata(ctx); len(items) != 0 {
		t.Fatal("locked vault must list nothing")
	}
	if _, err := store.DeleteItem(ctx, login.ID); !errors.Is(err, ErrLocked) {
		t.Fatalf("delete while locked: %v", err)
	}
}

type denyBiometric struct{}

func (denyBiometric) Verify(context.Context, string) bool { return false }

func TestAddItemRefusesWhenUnlockDenied(t *testing.T) {
	store := NewStore(StoreOptions{PolicyPath: filepath.Join(t.TempDir(), "p.json"), Biometric: denyBiometric{}})
	_, err := store.AddItem(context.Background(), AddParams{Type: TypeLogin, Label: "x", AllowedOrigin: "https://a.test", Secret: Secret{Password: "p"}})
	if !errors.Is(err, ErrLocked) {
		t.Fatalf("expected ErrLocked, got %v", err)
	}
}

func TestSecretNeverSerializesOrPrints(t *testing.T) {
	s := Secret{Username: "alice", Password: secretPW, CVV: "123"}
	b, _ := json.Marshal(map[string]any{"s": s, "p": &s})
	var buf bytes.Buffer
	slog.New(slog.NewJSONHandler(&buf, nil)).Info("x", "secret", s)
	for _, out := range []string{string(b), fmt.Sprint(s), fmt.Sprintf("%+v %#v %v", s, s, &s), buf.String()} {
		if strings.Contains(out, secretPW) || strings.Contains(out, "alice") {
			t.Fatalf("secret leaked: %s", out)
		}
	}
	var in Secret
	if err := json.Unmarshal([]byte(`{"username":"bob","password":"pw"}`), &in); err != nil || in.Password != "pw" || in.Username != "bob" {
		t.Fatalf("decode: %+v %v", in, err)
	}
}

func TestGenerateAndFillPassword(t *testing.T) {
	ctx := context.Background()
	dir := t.TempDir()
	cdp := newVaultMock()
	page := ripplewright.NewPage(ripplewright.Options{CDP: cdp, ArtifactDir: dir, DownloadDir: dir})
	_, _ = page.Snapshot(ctx)
	b := NewBridge(BridgeOptions{Store: NewStore(StoreOptions{PolicyPath: filepath.Join(dir, "p.json")}), Page: page})
	res, err := b.GenerateAndFillPassword(ctx, "f0:e1", "f0:e1")
	if err != nil || res.Length != 20 || !res.Generated {
		t.Fatalf("%+v %v", res, err)
	}
	got := cdp.texts()
	if len(got) != 2 || got[0] != got[1] || len(got[0]) != 20 {
		t.Fatalf("inserted %v", got)
	}
	for _, r := range got[0] {
		if !strings.ContainsRune(passwordCharset, r) {
			t.Fatalf("char %q outside charset", r)
		}
	}
}

func TestReplVaultBinding(t *testing.T) {
	ctx := context.Background()
	dir := t.TempDir()
	store := NewStore(StoreOptions{PolicyPath: filepath.Join(dir, "p.json"), Backend: NewMemoryBackend()})
	meta, _ := store.AddItem(ctx, AddParams{Type: TypeLogin, Label: "S", AllowedOrigin: "https://staging.example.com", Secret: Secret{Password: secretPW}})
	cdp := newVaultMock()
	page := ripplewright.NewPage(ripplewright.Options{CDP: cdp, ArtifactDir: dir, DownloadDir: dir})
	b := NewBridge(BridgeOptions{Store: store, Page: page})

	out, err := ripplewright.RunRepl(ctx, ripplewright.ReplParams{
		Page: page, Bindings: map[string]ripplewright.Binding{"vault": b.ReplBinding()},
		Code: `await page.snapshot(); return await vault.fill('f0:e1', '` + meta.ID + `');`,
	})
	if err != nil {
		t.Fatal(err)
	}
	if strings.Contains(out.Output, secretPW) || !strings.Contains(out.Output, `"filledFields"`) {
		t.Fatalf("repl output %q", out.Output)
	}
	if got := cdp.texts(); len(got) != 1 || got[0] != secretPW {
		t.Fatalf("inserted %v", got)
	}
}
