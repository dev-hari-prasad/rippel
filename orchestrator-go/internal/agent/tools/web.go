package tools

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"html"
	"io"
	"net"
	"net/http"
	"net/netip"
	"net/url"
	"regexp"
	"strings"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/agent/llm"
)

const (
	webFetchMaxBody    = 2 << 20 // 2 MiB raw download cap
	webFetchDefaultOut = 32 << 10
	webFetchMaxOut     = 64 << 10
	webFetchTimeout    = 20 * time.Second
)

// WebFetch fetches a web page over HTTP(S) and extracts readable text.
// Private/loopback/link-local IPs are blocked unless explicitly listed in AllowedHosts.
type WebFetch struct {
	AllowedHosts []string
	HTTP         *http.Client
}

func (WebFetch) Kind() Kind { return KindRead }
func (WebFetch) Spec() llm.ToolSpec {
	return spec("web_fetch", "Fetch an http/https URL and return readable text (HTML stripped). Blocks private/loopback IPs unless configured.",
		`{"type":"object","properties":{"url":{"type":"string","description":"http or https URL to fetch"},"max_bytes":{"type":"integer","description":"Optional max characters to return (default 32768, max 65536)"}},"required":["url"]}`)
}

func (w WebFetch) Run(ctx context.Context, _ *Env, args json.RawMessage) (string, error) {
	var a struct {
		URL      string `json:"url"`
		MaxBytes int    `json:"max_bytes"`
	}
	if err := decode(args, &a); err != nil {
		return "", err
	}
	u, err := url.Parse(strings.TrimSpace(a.URL))
	if err != nil || (u.Scheme != "http" && u.Scheme != "https") || u.Hostname() == "" {
		return "", errors.New("url must be a valid http or https URL")
	}
	if err := w.checkHost(ctx, u.Hostname()); err != nil {
		return "", err
	}

	maxOut := a.MaxBytes
	if maxOut <= 0 {
		maxOut = webFetchDefaultOut
	}
	if maxOut > webFetchMaxOut {
		maxOut = webFetchMaxOut
	}

	hc := w.client()
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, u.String(), nil)
	if err != nil {
		return "", err
	}
	req.Header.Set("User-Agent", "RippleAgent/1.0")
	req.Header.Set("Accept", "text/html,application/xhtml+xml,text/plain,application/json;q=0.9,*/*;q=0.5")

	res, err := hc.Do(req)
	if err != nil {
		return "", err
	}
	defer res.Body.Close()

	if res.StatusCode >= 400 {
		return "", fmt.Errorf("HTTP %d %s", res.StatusCode, res.Status)
	}
	raw, err := io.ReadAll(io.LimitReader(res.Body, webFetchMaxBody))
	if err != nil {
		return "", err
	}

	ct := strings.ToLower(res.Header.Get("Content-Type"))
	text := string(raw)
	title := ""
	if strings.Contains(ct, "html") || looksLikeHTML(text) {
		title, text = extractHTMLText(text)
	}

	var out strings.Builder
	fmt.Fprintf(&out, "URL: %s\nStatus: %d\n", res.Request.URL.String(), res.StatusCode)
	if title != "" {
		fmt.Fprintf(&out, "Title: %s\n", title)
	}
	out.WriteString("\n")
	out.WriteString(strings.TrimSpace(text))
	return Truncate(out.String(), maxOut), nil
}

func (w WebFetch) isAllowedHost(host string) bool {
	h := strings.ToLower(strings.TrimSpace(host))
	for _, allowed := range w.AllowedHosts {
		a := strings.ToLower(strings.TrimSpace(allowed))
		if a == "" {
			continue
		}
		if a == h || a == "*" {
			return true
		}
	}
	return false
}

func (w WebFetch) checkHost(ctx context.Context, host string) error {
	if w.isAllowedHost(host) {
		return nil
	}
	if addr, err := netip.ParseAddr(host); err == nil {
		if isBlockedAddr(addr) {
			return fmt.Errorf("blocked private or loopback IP %s", addr)
		}
		return nil
	}
	if strings.EqualFold(host, "localhost") || strings.HasSuffix(strings.ToLower(host), ".localhost") {
		return fmt.Errorf("blocked local host %q", host)
	}
	ips, err := net.DefaultResolver.LookupNetIP(ctx, "ip", host)
	if err != nil {
		return fmt.Errorf("resolve %s: %w", host, err)
	}
	for _, ip := range ips {
		if isBlockedAddr(ip) {
			return fmt.Errorf("blocked private or loopback IP %s for %s", ip, host)
		}
	}
	return nil
}

func (w WebFetch) client() *http.Client {
	if w.HTTP != nil {
		return w.HTTP
	}
	dialer := &net.Dialer{Timeout: 10 * time.Second}
	tr := &http.Transport{
		Proxy: http.ProxyFromEnvironment,
		DialContext: func(ctx context.Context, network, addr string) (net.Conn, error) {
			host, port, err := net.SplitHostPort(addr)
			if err != nil {
				return nil, err
			}
			if w.isAllowedHost(host) {
				return dialer.DialContext(ctx, network, addr)
			}
			if ip, err := netip.ParseAddr(host); err == nil {
				if isBlockedAddr(ip) {
					return nil, fmt.Errorf("blocked private or loopback IP %s", ip)
				}
				return dialer.DialContext(ctx, network, addr)
			}
			ips, err := net.DefaultResolver.LookupNetIP(ctx, "ip", host)
			if err != nil {
				return nil, err
			}
			for _, ip := range ips {
				if isBlockedAddr(ip) {
					return nil, fmt.Errorf("blocked private or loopback IP %s for %s", ip, host)
				}
			}
			return dialer.DialContext(ctx, network, net.JoinHostPort(ips[0].String(), port))
		},
	}
	return &http.Client{
		Timeout:   webFetchTimeout,
		Transport: tr,
		CheckRedirect: func(req *http.Request, via []*http.Request) error {
			if len(via) >= 10 {
				return errors.New("too many redirects")
			}
			if req.URL.Scheme != "http" && req.URL.Scheme != "https" {
				return errors.New("redirect to non-http(s) URL blocked")
			}
			return w.checkHost(req.Context(), req.URL.Hostname())
		},
	}
}

var cgnatPrefix = netip.MustParsePrefix("100.64.0.0/10")

func isBlockedAddr(ip netip.Addr) bool {
	ip = ip.Unmap()
	return ip.IsLoopback() || ip.IsPrivate() || ip.IsLinkLocalUnicast() ||
		ip.IsLinkLocalMulticast() || ip.IsMulticast() || ip.IsUnspecified() ||
		cgnatPrefix.Contains(ip)
}

var (
	reStripBlocks = regexp.MustCompile(`(?is)<(script|style|noscript|svg|template)\b[^>]*>.*?</\s*(script|style|noscript|svg|template)\s*>`)
	reTitle       = regexp.MustCompile(`(?is)<title\b[^>]*>(.*?)</title>`)
	reBlockBreak  = regexp.MustCompile(`(?i)</?(p|div|br|li|tr|h[1-6]|section|article|header|footer|blockquote|pre)\b[^>]*>`)
	reAnyTag      = regexp.MustCompile(`<[^>]+>`)
	reSpaces      = regexp.MustCompile(`[ \t\r]+`)
	reBlankLines  = regexp.MustCompile(`\n{3,}`)
)

func looksLikeHTML(s string) bool {
	trimmed := strings.TrimSpace(strings.ToLower(s))
	return strings.HasPrefix(trimmed, "<!doctype html") || strings.HasPrefix(trimmed, "<html")
}

func extractHTMLText(raw string) (string, string) {
	title := ""
	if m := reTitle.FindStringSubmatch(raw); len(m) > 1 {
		title = strings.TrimSpace(html.UnescapeString(reAnyTag.ReplaceAllString(m[1], "")))
	}
	s := reStripBlocks.ReplaceAllString(raw, " ")
	s = reBlockBreak.ReplaceAllString(s, "\n")
	s = reAnyTag.ReplaceAllString(s, " ")
	s = html.UnescapeString(s)
	lines := strings.Split(s, "\n")
	for i, line := range lines {
		lines[i] = strings.TrimSpace(reSpaces.ReplaceAllString(line, " "))
	}
	s = strings.Join(lines, "\n")
	s = reBlankLines.ReplaceAllString(s, "\n\n")
	return title, strings.TrimSpace(s)
}
