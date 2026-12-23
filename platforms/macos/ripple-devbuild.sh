#!/bin/zsh
# One-time setup of a fast-iteration dev build in out/Dev.
#
# out/Default is an official ThinLTO build: every C++ change relinks the whole
# browser (~6 min). out/Dev is a non-official component build: the browser is
# split into many small libraries, so after this first full compile a change
# relinks only the library it touched (seconds, not minutes).
#
# The first build compiles everything (different compiler flags, so neither
# out/Default nor ccache can be reused). At 4 jobs with nice 15 (no taskpolicy -b)
# that takes ~3-4 hours (ideal to run overnight). Once out/Dev/Ripple.app exists,
# ripple-dev.sh uses it automatically.
#
# Follows the AGENTS.md build policy: arm64, 4 local jobs, nice 15, everything
# inside platforms/macos/build (mounted at /Volumes/RippleBuild).

set -u

ROOT=${0:A:h}
if [[ -d /Volumes/RippleBuild/src ]]; then
  BUILD_ROOT=/Volumes/RippleBuild
else
  BUILD_ROOT=$ROOT/build
fi
SRC=$BUILD_ROOT/src
LOG=$ROOT/build/ripple-devbuild.log

export PATH="$SRC/third_party/depot_tools:$PATH"
export CCACHE_DIR=$BUILD_ROOT/ccache
export CCACHE_MAXSIZE=${CCACHE_MAXSIZE:-40G}
export VPYTHON_VIRTUALENV_ROOT=$BUILD_ROOT/.vpython-root
export CIPD_CACHE_DIR=$BUILD_ROOT/.cipd_cache
LOCAL_JOBS=${LOCAL_JOBS:-4}

log() { print -r -- "[$(date +%H:%M:%S)] $*" | tee -a "$LOG"; }

cd "$SRC" || exit 1
mkdir -p out/Dev

# Same feature set as the release build, minus the official/LTO/PGO settings.
grep -vE '^(is_official_build|pgo_data_path|symbol_level|blink_symbol_level|v8_symbol_level|is_component_build|is_debug|use_thin_lto|enable_dsyms)\b' \
  out/Default/args.gn >out/Dev/args.gn
cat >>out/Dev/args.gn <<'EOF'

# ripple-devbuild.sh: fast-iteration settings.
is_official_build = false
is_debug = false
is_component_build = true
use_thin_lto = false
enable_dsyms = false
dcheck_always_on = false
symbol_level = 0
blink_symbol_level = 0
v8_symbol_level = 0
EOF

log "gn gen out/Dev"
nice -n 15 buildtools/mac/gn gen out/Dev >>"$LOG" 2>&1 || {
  log "gn gen failed; see $LOG"
  exit 1
}

# Do not compete with another build of this tree.
while pgrep -f "siso ninja -C out/Default" >/dev/null; do
  log "waiting for the out/Default build to finish..."
  sleep 30
done

log "building out/Dev (first build compiles everything; ~3-4 hours on P-cores with nice 15)"
start=$SECONDS
if nice -n 15 third_party/siso/cipd/siso ninja -C out/Dev -local_jobs "$LOCAL_JOBS" \
     --fast_local chrome >>"$LOG" 2>&1; then
  log "out/Dev ready in $(((SECONDS - start) / 60)) min: $SRC/out/Dev/Ripple.app"
else
  log "out/Dev build FAILED; errors:"
  perl -pe 's/\e\[[0-9;]*m//g' "$LOG" | grep -E "error:|FAILED:" |
    cut -c1-240 | tail -20
  exit 1
fi
