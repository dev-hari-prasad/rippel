#!/bin/bash -eu

_root_dir="$(dirname "$(dirname "$(readlink -f "$0")")")"
_ungoogled_repo="$(cd "$_root_dir/../../core" && pwd)"

printf '%s-%s.%s' $(cat $_ungoogled_repo/chromium_version.txt) $(cat $_ungoogled_repo/revision.txt) $(cat $_root_dir/revision.txt)
