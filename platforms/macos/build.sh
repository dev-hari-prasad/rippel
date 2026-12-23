#!/usr/bin/env bash

set -euo pipefail

_root_dir="$(dirname "$(greadlink -f "$0")")"
source "$_root_dir/devutils/shared.sh"
_download=true
while getopts 'cd' option; do
  case "$option" in
    c) _download=false ;;
    d) _download=true ;;
    *) echo "Usage: $0 [-c|-d] [arm64|x86_64]" >&2; exit 2 ;;
  esac
done
shift "$((OPTIND - 1))"

_arch="${1:-arm64}"
case "$_arch" in
  arm64|x86_64) ;;
  *) echo "Usage: $0 [-c|-d] [arm64|x86_64]" >&2; exit 2 ;;
esac

prepare_sources "$_download"
configure_build "$_arch" release

ripple_build chrome/installer/mac

# Ripple's agent service ships inside the app, next to the browser
# executable; the browser starts and stops it (RippleAiSettingsHandler).
_goarch="arm64"
[ "$_arch" = "x86_64" ] && _goarch="amd64"
(cd "$_root_dir/../../orchestrator-go" &&
  CGO_ENABLED=0 GOOS=darwin GOARCH="$_goarch" go build -trimpath \
    -ldflags '-s -w' \
    -o "$_src_dir/out/Default/Ripple.app/Contents/MacOS/ripple-orchestrator" \
    ./cmd/ripple-orchestrator)

"$_root_dir/sign_and_package_app.sh"
