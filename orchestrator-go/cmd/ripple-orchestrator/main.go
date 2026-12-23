// Command ripple-orchestrator is the Ripple Browser agent sidecar: a single
// static binary serving the token-authenticated RPC API on 127.0.0.1:4280.
//
// Environment (unchanged from the TypeScript daemon):
//
//	RIPPLE_HOME               base dir for threads/memory/skills/policies (default ~/.ripple)
//	RIPPLE_ORCHESTRATOR_PORT  RPC port (default 4280)
//	RIPPLE_DEV_TOKEN          bearer token (default: random per launch)
//	RIPPLE_LOGIN_DATA_PATH    Chromium "Login Data" path for Blink Vault metadata
//	RIPPLE_REQUIRE_TOUCH_ID   "1" to require Touch ID for Vault unlock (macOS)
//
// Flags override the environment. Exit codes: 0 after a graceful shutdown on
// SIGINT/SIGTERM, 1 on startup failure, 2 on invalid flags.
package main

import (
	"context"
	"flag"
	"fmt"
	"log/slog"
	"os"
	"os/signal"
	"syscall"
	"time"

	"github.com/ripple-browser/ripple/orchestrator-go/internal/orchestrator"
)

var version = "dev"

func main() { os.Exit(run()) }

func run() int {
	fs := flag.NewFlagSet("ripple-orchestrator", flag.ContinueOnError)
	port := fs.Int("port", -1, "RPC port (overrides RIPPLE_ORCHESTRATOR_PORT; 0 = ephemeral)")
	host := fs.String("host", "127.0.0.1", "bind address")
	home := fs.String("home", "", "base directory (overrides RIPPLE_HOME)")
	showVersion := fs.Bool("version", false, "print version and exit")
	// Set by the browser when it launches the bundled sidecar: exit when the
	// browser goes away (including crashes) and keep the token out of logs;
	// the browser reads it from the owner-only orchestrator.json instead.
	embedded := fs.Bool("embedded", false, "run as the browser's embedded agent service")
	if err := fs.Parse(os.Args[1:]); err != nil {
		return 2
	}
	if *showVersion {
		fmt.Println(version)
		return 0
	}

	logger := slog.New(slog.NewTextHandler(os.Stderr, &slog.HandlerOptions{Level: slog.LevelInfo}))
	opts := orchestrator.Options{Host: *host, BaseDir: *home, Logger: logger}
	if *port >= 0 {
		opts.Port = port
	}

	d, err := orchestrator.Start(opts)
	if err != nil {
		fmt.Fprintf(os.Stderr, "ripple-orchestrator: %v\n", err)
		return 1
	}
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()
	if *embedded {
		fmt.Printf("Ripple Orchestrator listening on http://%s:%d (embedded)\n", d.Info.Host, d.Info.Port)
		go exitWithParent(ctx, stop)
	} else {
		// Ready line is part of the launch contract (scripts/dev.mjs, tooling).
		fmt.Printf("Ripple Orchestrator listening on http://%s:%d (token: %s)\n", d.Info.Host, d.Info.Port, d.Info.Token)
	}
	<-ctx.Done()
	stop()

	shutdownCtx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
	defer cancel()
	if err := d.Stop(shutdownCtx); err != nil {
		logger.Warn("shutdown incomplete", "err", err)
	}
	return 0
}

// exitWithParent cancels the daemon once its parent (the browser) is gone:
// on macOS an orphaned process is re-parented, so the parent pid changes.
func exitWithParent(ctx context.Context, stop context.CancelFunc) {
	parent := os.Getppid()
	t := time.NewTicker(time.Second)
	defer t.Stop()
	for {
		select {
		case <-ctx.Done():
			return
		case <-t.C:
			if os.Getppid() != parent {
				stop()
				return
			}
		}
	}
}
