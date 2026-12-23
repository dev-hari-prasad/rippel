// Package cua is the optional OS computer-use fallback exposed inside
// Ripplewright as `computer`, with explicit effect verification and
// retry-safety reporting on every action.
package cua

import "context"

// Effect describes what an action verifiably did.
type Effect string

const (
	EffectConfirmed     Effect = "confirmed"
	EffectUnverifiable  Effect = "unverifiable"
	EffectSuspectedNoop Effect = "suspected_noop"
	EffectRefused       Effect = "refused"
)

// RetrySafety says whether an action may be retried.
type RetrySafety string

const (
	RetryNotStarted RetrySafety = "NotStarted"
	RetryCompleted  RetrySafety = "Completed"
	RetryUnknown    RetrySafety = "Unknown"
)

// Result is the outcome of a computer-use action.
type Result struct {
	OK          bool        `json:"ok"`
	Effect      Effect      `json:"effect"`
	RetrySafety RetrySafety `json:"retrySafety"`
	Data        any         `json:"data,omitempty"`
	Reason      string      `json:"reason,omitempty"`
}

// App is a running application.
type App struct {
	Name    string `json:"name"`
	PID     int    `json:"pid"`
	Focused bool   `json:"focused"`
}

// Rect is a screen region.
type Rect struct {
	X      float64 `json:"x"`
	Y      float64 `json:"y"`
	Width  float64 `json:"width"`
	Height float64 `json:"height"`
}

// WindowState is an app's front window.
type WindowState struct {
	Title  string `json:"title"`
	Bounds Rect   `json:"bounds"`
}

// Driver is the platform backend (e.g. @trycua/cua-driver over IPC).
type Driver interface {
	ListApps(ctx context.Context) ([]App, error)
	GetWindowState(ctx context.Context, appName string) (WindowState, error)
	Click(ctx context.Context, x, y float64) (Result, error)
	TypeText(ctx context.Context, text string) (Result, error)
	Zoom(ctx context.Context, region Rect) (Result, error) // Data: {imageBase64}
}

// Fallback wraps an optional Driver; with none, every action is refused.
type Fallback struct {
	driver Driver
}

// New returns a Fallback; driver may be nil.
func New(driver Driver) *Fallback { return &Fallback{driver: driver} }

var notConfigured = Result{OK: false, Effect: EffectRefused, RetrySafety: RetryNotStarted, Reason: "CUA driver not configured"}

// IsAvailable reports whether a driver is configured.
func (f *Fallback) IsAvailable() bool { return f.driver != nil }

func (f *Fallback) ListApps(ctx context.Context) (Result, error) {
	if f.driver == nil {
		return notConfigured, nil
	}
	apps, err := f.driver.ListApps(ctx)
	if err != nil {
		return Result{}, err
	}
	return Result{OK: true, Effect: EffectConfirmed, RetrySafety: RetryCompleted, Data: apps}, nil
}

func (f *Fallback) GetWindowState(ctx context.Context, appName string) (Result, error) {
	if f.driver == nil {
		return notConfigured, nil
	}
	st, err := f.driver.GetWindowState(ctx, appName)
	if err != nil {
		return Result{}, err
	}
	return Result{OK: true, Effect: EffectConfirmed, RetrySafety: RetryCompleted, Data: st}, nil
}

func (f *Fallback) Click(ctx context.Context, x, y float64) (Result, error) {
	if f.driver == nil {
		return notConfigured, nil
	}
	return f.driver.Click(ctx, x, y)
}

func (f *Fallback) TypeText(ctx context.Context, text string) (Result, error) {
	if f.driver == nil {
		return notConfigured, nil
	}
	return f.driver.TypeText(ctx, text)
}

func (f *Fallback) Zoom(ctx context.Context, region Rect) (Result, error) {
	if f.driver == nil {
		return notConfigured, nil
	}
	return f.driver.Zoom(ctx, region)
}
