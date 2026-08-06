#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)
cache=$(mktemp -d "${TMPDIR:-/tmp}/dusk-nod-cargo.XXXXXX")
build=$(mktemp -d "${TMPDIR:-/tmp}/dusk-rhash-repro.XXXXXX")
trap 'rm -rf -- "$cache" "$build"' EXIT

CARGO_HOME="$cache" "$root/scripts/bootstrap.sh"
# shellcheck source=../../scripts/env-android.sh
source "$root/scripts/env-android.sh"
CARGO_HOME="$cache" "$DUSK_CMAKE" -S "$root/tools/rhash-cli" -B "$build" -G Ninja \
  -DCMAKE_MAKE_PROGRAM="$ANDROID_NINJA"
CARGO_HOME="$cache" "$DUSK_CMAKE" --build "$build" --parallel 4
ctest --test-dir "$build" --output-on-failure

printf '%s\n' 'rhash reproducibility test: passed'
