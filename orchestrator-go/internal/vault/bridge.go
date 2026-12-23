package vault

import (
	"context"
	"crypto/rand"
	"errors"
	"fmt"
	"math/big"
	"strings"

	"github.com/dop251/goja"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/jsutil"
	"github.com/ripple-browser/ripple/orchestrator-go/internal/ripplewright"
)

// Page is the subset of ripplewright.Page the bridge needs.
type Page interface {
	EvaluateString(ctx context.Context, expression string) (string, error)
	FillRef(ctx context.Context, ref, text string) error
	ResolveRef(ref string) (ripplewright.RefEntry, error)
}

// Field selects which secret field to inject.
type Field string

const (
	FieldPassword   Field = "password"
	FieldUsername   Field = "username"
	FieldTOTP       Field = "totp"
	FieldCardNumber Field = "cardNumber"
	FieldCVV        Field = "cvv"
)

// FillResult never contains secret characters.
type FillResult struct {
	OK           bool     `json:"ok"`
	FilledFields []string `json:"filledFields"`
	Warning      string   `json:"warning,omitempty"`
}

// GenerateResult reports a generated password's length only.
type GenerateResult struct {
	OK        bool `json:"ok"`
	Generated bool `json:"generated"`
	Length    int  `json:"length"`
}

// ApprovalFunc asks the user to approve a fill.
type ApprovalFunc func(ctx context.Context, item ItemMetadata, origin string) (bool, error)

// BridgeOptions configures a Bridge.
type BridgeOptions struct {
	Store           *Store
	Page            Page
	IsIncognito     func() bool
	RequestApproval ApprovalFunc
}

// Bridge is the blind-fill surface exposed to Ripplewright as `vault`.
type Bridge struct {
	store       *Store
	page        Page
	isIncognito func() bool
	approve     ApprovalFunc
}

// ErrIncognito is returned for every Vault call in an Incognito container.
var ErrIncognito = errors.New("Blink Vault is hard-disabled in Incognito containers")

// NewBridge builds a Bridge.
func NewBridge(o BridgeOptions) *Bridge {
	if o.IsIncognito == nil {
		o.IsIncognito = func() bool { return false }
	}
	return &Bridge{store: o.Store, page: o.Page, isIncognito: o.IsIncognito, approve: o.RequestApproval}
}

func (b *Bridge) assertNotIncognito() error {
	if b.isIncognito() {
		return ErrIncognito
	}
	return nil
}

// ListForOrigin returns metadata only.
func (b *Bridge) ListForOrigin(ctx context.Context, origin string) ([]ItemMetadata, error) {
	if err := b.assertNotIncognito(); err != nil {
		return nil, err
	}
	return b.store.ListForOrigin(ctx, origin)
}

// Fill injects one secret field into ref after policy, exact-origin and
// approval checks. The plaintext only travels Store → CDP Input.insertText.
func (b *Bridge) Fill(ctx context.Context, ref, itemID string, field Field) (FillResult, error) {
	if field == "" {
		field = FieldPassword
	}
	if err := b.assertNotIncognito(); err != nil {
		return FillResult{}, err
	}
	meta, err := b.store.MetadataByID(ctx, itemID)
	if err != nil {
		return FillResult{}, err
	}
	if meta == nil {
		return FillResult{}, fmt.Errorf("Credential not found or Blink Vault is locked: %s", itemID)
	}
	if meta.Policy == PolicyNever {
		return FillResult{}, fmt.Errorf(`Blink Vault access denied by policy ("never") for %s`, meta.Label)
	}

	// Re-verify activeTab.origin === allowedOrigin immediately before injection.
	activeURL, err := b.page.EvaluateString(ctx, "location.href")
	if err != nil {
		return FillResult{}, err
	}
	activeOrigin, err := jsutil.Origin(activeURL)
	if err != nil {
		return FillResult{}, err
	}
	if activeOrigin != meta.AllowedOrigin {
		return FillResult{}, fmt.Errorf("Origin mismatch: active tab is %s, credential is restricted to %s", activeOrigin, meta.AllowedOrigin)
	}

	if meta.Policy == PolicyAskEveryTime || meta.Type == TypeCard {
		if b.approve == nil {
			return FillResult{}, fmt.Errorf("Approval required for %s (%s), but no approval handler is wired", meta.Label, meta.Type)
		}
		ok, err := b.approve(ctx, *meta, activeOrigin)
		if err != nil {
			return FillResult{}, err
		}
		if !ok {
			return FillResult{}, fmt.Errorf("User denied Blink Vault fill for %s", meta.Label)
		}
	}

	secret, err := b.store.secretForBlindFill(ctx, itemID, activeOrigin)
	if err != nil {
		return FillResult{}, err
	}
	if secret == nil {
		return FillResult{}, fmt.Errorf("Unable to fetch credential secret for %s", meta.Label)
	}
	var value string
	switch field {
	case FieldPassword:
		value = secret.Password
	case FieldUsername:
		value = secret.Username
	case FieldTOTP:
		value = secret.TOTPSecret
	case FieldCardNumber:
		value = secret.CardNumber
	case FieldCVV:
		value = secret.CVV
	}
	*secret = Secret{} // drop our copy as soon as the value is selected
	if value == "" {
		return FillResult{}, fmt.Errorf(`Credential %s has no value for field "%s"`, meta.Label, field)
	}

	if err := b.page.FillRef(ctx, ref, value); err != nil {
		// Never wrap with value context; the CDP error carries no secret.
		return FillResult{}, err
	}

	res := FillResult{OK: true, FilledFields: []string{string(field)}}
	if field == FieldPassword {
		if e, err := b.page.ResolveRef(ref); err == nil && e.BackendDOMNodeID != nil {
			t, err := b.page.EvaluateString(ctx, `document.activeElement?.getAttribute('type') ?? ''`)
			if err == nil && strings.ToLower(t) == "text" {
				res.Warning = `Password input type changed to "text" after vault.fill(); potential shoulder-surf or exfiltration risk.`
			}
		}
	}
	return res, nil
}

const passwordCharset = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789!@#$%^&*_-"

func generateStrongPassword(n int) (string, error) {
	var sb strings.Builder
	max := big.NewInt(int64(len(passwordCharset)))
	for range n {
		i, err := rand.Int(rand.Reader, max) // unbiased, unlike byte % len
		if err != nil {
			return "", err
		}
		sb.WriteByte(passwordCharset[i.Int64()])
	}
	return sb.String(), nil
}

// GenerateAndFillPassword fills a fresh 20-char password into passwordRef
// (and confirmRef, if set) without ever returning it.
func (b *Bridge) GenerateAndFillPassword(ctx context.Context, passwordRef, confirmRef string) (GenerateResult, error) {
	if err := b.assertNotIncognito(); err != nil {
		return GenerateResult{}, err
	}
	pw, err := generateStrongPassword(20)
	if err != nil {
		return GenerateResult{}, err
	}
	if err := b.page.FillRef(ctx, passwordRef, pw); err != nil {
		return GenerateResult{}, err
	}
	if confirmRef != "" {
		if err := b.page.FillRef(ctx, confirmRef, pw); err != nil {
			return GenerateResult{}, err
		}
	}
	return GenerateResult{OK: true, Generated: true, Length: len(pw)}, nil
}

// ReplBinding exposes the bridge as the `vault` global in the Ripplewright REPL.
func (b *Bridge) ReplBinding() ripplewright.Binding {
	return func(vm *goja.Runtime, h *ripplewright.JSHelper) goja.Value {
		str := func(c goja.FunctionCall, i int) string {
			a := c.Argument(i)
			if goja.IsUndefined(a) || goja.IsNull(a) {
				return ""
			}
			return a.String()
		}
		o := vm.NewObject()
		_ = o.Set("listForOrigin", h.Async(func(c goja.FunctionCall) (any, error) {
			return b.ListForOrigin(h.Ctx(), str(c, 0))
		}))
		_ = o.Set("fill", h.Async(func(c goja.FunctionCall) (any, error) {
			return b.Fill(h.Ctx(), str(c, 0), str(c, 1), Field(str(c, 2)))
		}))
		_ = o.Set("generateAndFillPassword", h.Async(func(c goja.FunctionCall) (any, error) {
			return b.GenerateAndFillPassword(h.Ctx(), str(c, 0), str(c, 1))
		}))
		return o
	}
}
