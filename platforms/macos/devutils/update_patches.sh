#!/bin/bash -eux

PLATFORM_ROOT=$(dirname $(dirname $(greadlink -f ${BASH_SOURCE[0]})))
UNGOOGLED_REPO="$(cd "$PLATFORM_ROOT/../../core" && pwd)"

_command=$1

$UNGOOGLED_REPO/devutils/update_platform_patches.py $_command $PLATFORM_ROOT/patches
