#!/bin/zsh
# Ripple native UI dev loop: save a file -> incremental build -> relaunch.
#
# Native browser UI (C++ Views) cannot hot-reload: every change has to be
# compiled and the framework relinked. This script makes that loop hands-off:
# it watches the sources, rebuilds only what changed (same out/Default as the
# release build, nothing from scratch) and restarts the dev Ripple instance
# with its tabs restored.
#
# Usage: platforms/macos/ripple-dev.sh          # build, launch, then watch
#        platforms/macos/ripple-dev.sh --once   # build and launch once
#
# Follows the AGENTS.md build policy: arm64 tree in platforms/macos/build
# (mounted at /Volumes/RippleBuild), 4 local jobs, nice 15 (no taskpolicy -b
# so P-cores are used when idle while foreground apps stay snappy), caches
# inside the build folder.

set -u

ROOT=${0:A:h}
CORE=${ROOT:h:h}/core/chromium
if [[ -d /Volumes/RippleBuild/src ]]; then
  BUILD_ROOT=/Volumes/RippleBuild
else
  BUILD_ROOT=$ROOT/build
fi
SRC=$BUILD_ROOT/src
# out/Dev (fast component build, from ripple-devbuild.sh) once it exists,
# else the official out/Default. Override with RIPPLE_OUT=Default|Dev.
if [[ -n "${RIPPLE_OUT:-}" ]]; then
  OUT_NAME=$RIPPLE_OUT
elif [[ -x "$SRC/out/Dev/Ripple.app/Contents/MacOS/Ripple" ]]; then
  OUT_NAME=Dev
else
  OUT_NAME=Default
fi
OUT=$SRC/out/$OUT_NAME
APP="$OUT/Ripple.app/Contents/MacOS/Ripple"
PROFILE=$ROOT/build/dev-profile
STATE=$ROOT/build/.ripple-dev
LOG=$ROOT/build/ripple-dev.log
POLL_SECONDS=${POLL_SECONDS:-2}

export PATH="$SRC/third_party/depot_tools:$PATH"
export CCACHE_DIR=$BUILD_ROOT/ccache
export CCACHE_MAXSIZE=${CCACHE_MAXSIZE:-40G}
export VPYTHON_VIRTUALENV_ROOT=$BUILD_ROOT/.vpython-root
export CIPD_CACHE_DIR=$BUILD_ROOT/.cipd_cache
LOCAL_JOBS=${LOCAL_JOBS:-4}

mkdir -p "$STATE" "$PROFILE"

# Ripple-authored files live in core/chromium and are copied into the
# Chromium tree. Upstream (patched) files are edited in the tree directly.
WATCH_CORE=("$CORE/chrome/browser/ripple" "$CORE/chrome/browser/ripple_flag_entries.h"
            "$CORE/chrome/browser/ripple_flag_choices.h")
WATCH_TREE=("$SRC/chrome/browser/ui/views" "$SRC/chrome/browser/ui/tabs"
            "$SRC/chrome/browser/ripple")

log() { print -r -- "[$(date +%H:%M:%S)] $*" | tee -a "$LOG"; }

sync_core() {
  rsync -a --checksum --exclude '*.md' "$CORE/chrome/browser/ripple/" \
    "$SRC/chrome/browser/ripple/"
  rsync -a --checksum "$CORE/chrome/browser/ripple_flag_entries.h" \
    "$CORE/chrome/browser/ripple_flag_choices.h" "$SRC/chrome/browser/"
}

build() {
  log "building out/$OUT_NAME (incremental)..."
  local start=$SECONDS
  if (cd "$SRC" && nice -n 15 third_party/siso/cipd/siso ninja -C "out/$OUT_NAME" \
        -local_jobs "$LOCAL_JOBS" --fast_local chrome) >"$STATE/build.log" 2>&1; then
    cat "$STATE/build.log" >>"$LOG"
    log "build ok in $((SECONDS - start))s"
    return 0
  fi
  cat "$STATE/build.log" >>"$LOG"
  log "build FAILED; errors:"
  # siso colors its output; strip ANSI codes before matching.
  perl -pe 's/\e\[[0-9;]*m//g' "$STATE/build.log" |
    grep -E "error:|FAILED:" | cut -c1-240 | tail -20
  return 1
}

stop_app() {
  local pid
  pid=$(cat "$STATE/pid" 2>/dev/null) || return 0
  if kill -0 "$pid" 2>/dev/null; then
    # SIGTERM is a clean shutdown, so the session is saved for restore.
    kill -TERM "$pid"
    for _ in {1..50}; do kill -0 "$pid" 2>/dev/null || break; sleep 0.2; done
    kill -0 "$pid" 2>/dev/null && kill -KILL "$pid"
  fi
  rm -f "$STATE/pid"
}

launch_app() {
  stop_app
  # `npm run dev` / `npm run dev:go` run the agent sidecar with RIPPLE_HOME at
  # .ripple/dev-home; ripple://settings/ai reads orchestrator.json from there.
  RIPPLE_HOME=${RIPPLE_HOME:-${ROOT:h:h}/.ripple/dev-home} \
  "$APP" --user-data-dir="$PROFILE" --restore-last-session \
    --enable-ui-devtools --use-mock-keychain --no-first-run \
    --no-default-browser-check >>"$STATE/app.log" 2>&1 &
  print $! >"$STATE/pid"
  log "Ripple running (pid $!, profile $PROFILE)"
}

changed_since_stamp() {
  [[ -f "$STATE/stamp" ]] || return 0
  [[ -n $(find "${WATCH_CORE[@]}" "${WATCH_TREE[@]}" -newer "$STATE/stamp" \
            \( -name '*.cc' -o -name '*.h' -o -name '*.mm' -o -name '*.gn' \
               -o -name '*.icon' \) -print -quit 2>/dev/null) ]]
}

# Ripple's agent service ships inside the app next to the browser executable;
# the browser starts it when needed and it exits with the browser.
bundle_agent_service() {
  local dest="$OUT/Ripple.app/Contents/MacOS/ripple-orchestrator"
  if (cd "${ROOT:h:h}/orchestrator-go" &&
        CGO_ENABLED=0 go build -trimpath -o "$dest" ./cmd/ripple-orchestrator) \
        >>"$LOG" 2>&1; then
    log "bundled agent service"
  else
    log "agent service build FAILED (see $LOG)"
  fi
}

cycle() {
  touch "$STATE/stamp.next"
  sync_core
  if build; then
    bundle_agent_service
    launch_app
  fi
  mv "$STATE/stamp.next" "$STATE/stamp"
}

trap 'stop_app; exit 0' INT TERM

cycle
[[ "${1:-}" == "--once" ]] && exit 0

log "watching for changes (Ctrl-C to stop)"
while true; do
  sleep "$POLL_SECONDS"
  if changed_since_stamp; then
    # Let an editor finish writing a burst of files.
    sleep 1
    cycle
  fi
done
