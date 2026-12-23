package jsutil

import (
	"regexp"
	"testing"
)

func TestOrigin(t *testing.T) {
	cases := map[string]string{
		"https://staging.example.com/login?x=1": "https://staging.example.com",
		"HTTPS://GitHub.com:443/a":              "https://github.com",
		"http://127.0.0.1:4100/next":            "http://127.0.0.1:4100",
		"http://localhost:80":                   "http://localhost",
		"http://[::1]:8080/":                    "http://[::1]:8080",
		"file:///etc/passwd":                    "null",
		"chrome://settings":                     "null",
	}
	for in, want := range cases {
		got, err := Origin(in)
		if err != nil || got != want {
			t.Errorf("Origin(%q) = %q, %v; want %q", in, got, err, want)
		}
	}
	for _, bad := range []string{"", "not a url", "https://"} {
		if _, err := Origin(bad); err == nil {
			t.Errorf("Origin(%q) should fail", bad)
		}
	}
}

func TestIDsAndStrings(t *testing.T) {
	if !regexp.MustCompile(`^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$`).MatchString(RandomUUID()) {
		t.Fatal("bad uuid")
	}
	if id := ShortID("evt_", 12); len(id) != 16 || id[12] != '-' {
		t.Fatalf("evt id %q", id)
	}
	if tok := RandomToken(24); len(tok) != 32 || !regexp.MustCompile(`^[A-Za-z0-9_-]+$`).MatchString(tok) {
		t.Fatalf("token %q", tok)
	}
	if got := Stringify("<a&b> \"q\" 😀"); got != `"<a&b> \"q\" 😀"` {
		t.Fatalf("stringify %s", got)
	}
	if Len("a😀") != 3 || Slice("a😀b", 2) != "a" || Slice("a😀b", 3) != "a😀" {
		t.Fatal("utf16 helpers")
	}
	if SafeID("thr/1 ü") != "thr_1__" {
		t.Fatalf("safe id %q", SafeID("thr/1 ü"))
	}
	if !Truthy("x") || Truthy("") || Truthy(0.0) || !Truthy(map[string]any{}) || Truthy(nil) {
		t.Fatal("truthy")
	}
}
