package llm

import (
	"bufio"
	"bytes"
	"context"
	"encoding/json"
	"io"
	"net/http"
	"strconv"
	"strings"
	"time"
)

// sseEvent is one server-sent event.
type sseEvent struct {
	Event string
	Data  []byte
}

// readSSE calls fn for each event until EOF, "[DONE]", or fn returns false.
func readSSE(r io.Reader, fn func(sseEvent) (bool, error)) error {
	sc := bufio.NewScanner(r)
	sc.Buffer(make([]byte, 0, 64*1024), 16<<20)
	var ev sseEvent
	var data bytes.Buffer
	flush := func() (bool, error) {
		if data.Len() == 0 && ev.Event == "" {
			return true, nil
		}
		ev.Data = bytes.TrimSuffix(data.Bytes(), []byte("\n"))
		data.Reset()
		if string(ev.Data) == "[DONE]" {
			return false, nil
		}
		cont, err := fn(ev)
		ev = sseEvent{}
		return cont, err
	}
	for sc.Scan() {
		line := sc.Text()
		switch {
		case line == "":
			cont, err := flush()
			if err != nil || !cont {
				return err
			}
		case strings.HasPrefix(line, ":"):
		case strings.HasPrefix(line, "event:"):
			ev.Event = strings.TrimSpace(line[6:])
		case strings.HasPrefix(line, "data:"):
			data.WriteString(strings.TrimPrefix(line[5:], " "))
			data.WriteByte('\n')
		}
	}
	if err := sc.Err(); err != nil {
		return err
	}
	_, err := flush()
	return err
}

// postJSON POSTs body with credentials and returns the streaming response.
func postJSON(ctx context.Context, hc *http.Client, url string, creds Credentials, extra http.Header, body any) (*http.Response, error) {
	b, err := json.Marshal(body)
	if err != nil {
		return nil, err
	}
	req, err := http.NewRequestWithContext(ctx, http.MethodPost, url, bytes.NewReader(b))
	if err != nil {
		return nil, err
	}
	req.Header.Set("Content-Type", "application/json")
	req.Header.Set("Accept", "text/event-stream")
	for k, v := range extra {
		req.Header[k] = v
	}
	if creds != nil {
		if err := creds.Authorize(ctx, req.Header); err != nil {
			return nil, err
		}
	}
	if hc == nil {
		hc = defaultHTTP
	}
	res, err := hc.Do(req)
	if err != nil {
		return nil, err
	}
	if res.StatusCode/100 != 2 {
		defer res.Body.Close()
		raw, _ := io.ReadAll(io.LimitReader(res.Body, 8<<10))
		he := &HTTPError{Status: res.StatusCode, Body: strings.TrimSpace(string(raw)), RetryAfter: parseRetryAfter(res.Header.Get("Retry-After"))}
		var parsed struct {
			Error struct {
				Code    any    `json:"code"`
				Type    string `json:"type"`
				Message string `json:"message"`
			} `json:"error"`
		}
		if json.Unmarshal(raw, &parsed) == nil && parsed.Error.Message != "" {
			he.Body = parsed.Error.Message
			if s, ok := parsed.Error.Code.(string); ok && s != "" {
				he.Code = s
			} else {
				he.Code = parsed.Error.Type
			}
		}
		return nil, he
	}
	return res, nil
}

func parseRetryAfter(v string) time.Duration {
	v = strings.TrimSpace(v)
	if v == "" {
		return 0
	}
	if secs, err := strconv.Atoi(v); err == nil {
		if secs > 0 {
			return time.Duration(secs) * time.Second
		}
		return 0
	}
	if t, err := http.ParseTime(v); err == nil {
		if d := time.Until(t); d > 0 {
			return d
		}
	}
	return 0
}
