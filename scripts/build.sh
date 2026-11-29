#!/bin/sh
# Build and validate OVATION locally. The vendored SDK stays untouched.
# Set OVATION_CLAP_HOST_API=1 only when the host API from ../../CLAP-HOST-API.md ships.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
export PATH="$ROOT/scripts/shims:$PATH"
if [ -z "${HOME:-}" ]; then HOME="${USERPROFILE:-$ROOT}"; export HOME; fi

CFLAGS="${CFLAGS:-}"
if [ "${OVATION_CLAP_HOST_API:-0}" = "1" ]; then
  CFLAGS="$CFLAGS -DOVATION_CLAP_HOST_API=1"
fi
export CFLAGS

sh sdk/tools/build.sh ../firmware/ovation
python3 scripts/package.py
node sdk/tools/vibe-check.mjs sdk/build/ovation.wasm \
  --manifest firmware/ovation/firmware.json --seconds 5
