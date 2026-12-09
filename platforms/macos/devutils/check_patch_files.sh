#!/bin/bash -eux

PLATFORM_ROOT=$(dirname $(dirname $(greadlink -f ${BASH_SOURCE[0]})))
UNGOOGLED_REPO="$(cd "$PLATFORM_ROOT/../../core" && pwd)"

$UNGOOGLED_REPO/devutils/check_patch_files.py -p $PLATFORM_ROOT/patches
