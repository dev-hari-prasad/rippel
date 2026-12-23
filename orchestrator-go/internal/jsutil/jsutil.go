// Package jsutil reproduces the few JavaScript runtime semantics the original
// TypeScript orchestrator relied on (ids, JSON.stringify, URL origins,
// UTF-16 string lengths) so the Go port emits identical bytes.
package jsutil

import (
	"bytes"
	"crypto/rand"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"net/url"
	"strings"
	"time"
	"unicode/utf16"
	"unicode/utf8"
)

// NowMillis mirrors Date.now().
func NowMillis() int64 { return time.Now().UnixMilli() }

// RandomUUID mirrors crypto.randomUUID() (RFC 4122 v4, lowercase).
func RandomUUID() string {
	var b [16]byte
	if _, err := rand.Read(b[:]); err != nil {
		panic(fmt.Sprintf("crypto/rand failed: %v", err))
	}
	b[6] = (b[6] & 0x0f) | 0x40
	b[8] = (b[8] & 0x3f) | 0x80
	h := hex.EncodeToString(b[:])
	return h[0:8] + "-" + h[8:12] + "-" + h[12:16] + "-" + h[16:20] + "-" + h[20:32]
}

// ShortID returns prefix + randomUUID().slice(0, n), matching the TS id formats
// (`thr_xxxxxxxx`, `evt_xxxxxxxx-xxx`, `chr_xxxxxxxx`).
func ShortID(prefix string, n int) string {
	return prefix + RandomUUID()[:n]
}

// RandomToken mirrors randomBytes(n).toString('base64url').
func RandomToken(n int) string {
	b := make([]byte, n)
	if _, err := rand.Read(b); err != nil {
		panic(fmt.Sprintf("crypto/rand failed: %v", err))
	}
	return base64.RawURLEncoding.EncodeToString(b)
}

// Stringify mirrors JSON.stringify(v) (no HTML escaping, no trailing newline).
func Stringify(v any) string {
	var buf bytes.Buffer
	enc := json.NewEncoder(&buf)
	enc.SetEscapeHTML(false)
	if err := enc.Encode(v); err != nil {
		return "null"
	}
	return strings.TrimSuffix(buf.String(), "\n")
}

// Marshal is json.Marshal without HTML escaping.
func Marshal(v any) ([]byte, error) {
	var buf bytes.Buffer
	enc := json.NewEncoder(&buf)
	enc.SetEscapeHTML(false)
	if err := enc.Encode(v); err != nil {
		return nil, err
	}
	return bytes.TrimSuffix(buf.Bytes(), []byte("\n")), nil
}

// MarshalIndent mirrors JSON.stringify(v, null, 2).
func MarshalIndent(v any) ([]byte, error) {
	var buf bytes.Buffer
	enc := json.NewEncoder(&buf)
	enc.SetEscapeHTML(false)
	enc.SetIndent("", "  ")
	if err := enc.Encode(v); err != nil {
		return nil, err
	}
	return bytes.TrimSuffix(buf.Bytes(), []byte("\n")), nil
}

// Len mirrors JavaScript's String.prototype.length (UTF-16 code units).
func Len(s string) int {
	n := 0
	for _, r := range s {
		w := utf16.RuneLen(r)
		if w < 0 {
			w = 1
		}
		n += w
	}
	return n
}

// Slice mirrors s.slice(0, n) on UTF-16 code units, without splitting a
// surrogate pair (the trailing half-pair is dropped).
func Slice(s string, n int) string {
	units := 0
	for i, r := range s {
		w := utf16.RuneLen(r)
		if w < 0 {
			w = 1
		}
		if units+w > n {
			return s[:i]
		}
		units += w
	}
	return s
}

// ByteLen mirrors Buffer.byteLength(s, 'utf8') for valid UTF-8 input.
func ByteLen(s string) int {
	if utf8.ValidString(s) {
		return len(s)
	}
	return len([]byte(strings.ToValidUTF8(s, "�")))
}

var defaultPorts = map[string]string{
	"http": "80", "https": "443", "ws": "80", "wss": "443", "ftp": "21",
}

// Origin mirrors `new URL(raw).origin` for the special schemes. It returns an
// error where the WHATWG URL constructor would throw.
func Origin(raw string) (string, error) {
	u, err := url.Parse(strings.TrimSpace(raw))
	if err != nil {
		return "", fmt.Errorf("Invalid URL: %s", raw)
	}
	if u.Scheme == "" {
		return "", fmt.Errorf("Invalid URL: %s", raw)
	}
	scheme := strings.ToLower(u.Scheme)
	if _, special := defaultPorts[scheme]; !special {
		// Opaque origins (file:, data:, custom schemes) serialize as "null".
		return "null", nil
	}
	host := strings.ToLower(u.Hostname())
	if host == "" {
		return "", fmt.Errorf("Invalid URL: %s", raw)
	}
	if strings.Contains(host, ":") {
		host = "[" + host + "]"
	}
	port := u.Port()
	if port == defaultPorts[scheme] {
		port = ""
	}
	if port != "" {
		return scheme + "://" + host + ":" + port, nil
	}
	return scheme + "://" + host, nil
}

// Hostname mirrors `new URL(raw).hostname`.
func Hostname(raw string) (string, error) {
	u, err := url.Parse(raw)
	if err != nil || u.Scheme == "" {
		return "", fmt.Errorf("Invalid URL: %s", raw)
	}
	return strings.ToLower(u.Hostname()), nil
}

// Truthy mirrors JavaScript Boolean(v) for decoded JSON values.
func Truthy(v any) bool {
	switch x := v.(type) {
	case nil:
		return false
	case bool:
		return x
	case string:
		return x != ""
	case float64:
		return x != 0 && x == x
	case int:
		return x != 0
	case json.Number:
		return x.String() != "0"
	default:
		return true
	}
}

// SafeID mirrors id.replace(/[^a-zA-Z0-9_-]/g, '_').
func SafeID(id string) string {
	var b strings.Builder
	for _, r := range id {
		switch {
		case r >= 'a' && r <= 'z', r >= 'A' && r <= 'Z', r >= '0' && r <= '9', r == '_', r == '-':
			b.WriteRune(r)
		default:
			// JS regex without /u flag replaces each UTF-16 unit.
			for i := 0; i < max(utf16.RuneLen(r), 1); i++ {
				b.WriteByte('_')
			}
		}
	}
	return b.String()
}
