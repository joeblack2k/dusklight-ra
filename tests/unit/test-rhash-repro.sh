#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)
cache=$(mktemp -d "${TMPDIR:-/tmp}/dusk-nod-cargo.XXXXXX")
build=$(mktemp -d "${TMPDIR:-/tmp}/dusk-rhash-repro.XXXXXX")
trap 'rm -rf -- "$cache" "$build"' EXIT

# shellcheck source=../../scripts/env-android.sh
source "$root/scripts/env-android.sh"
host_cmake=$DUSK_CMAKE
source "$root/scripts/env-android.sh"
[[ "$DUSK_CMAKE" == "$host_cmake" ]] ||
  { printf '%s\n' 'rhash reproducibility test: DUSK_CMAKE changed after repeated source' >&2; exit 1; }
"$root/scripts/build-rhash.sh"

CARGO_HOME="$cache" cargo fetch --locked --manifest-path "$root/third_party/nod/nod-ffi/Cargo.toml"
# shellcheck source=../../scripts/env-android.sh
source "$root/scripts/env-android.sh"
[[ "$DUSK_CMAKE" == "$host_cmake" ]] ||
  { printf '%s\n' 'rhash reproducibility test: DUSK_CMAKE changed before offline build' >&2; exit 1; }
CARGO_HOME="$cache" "$DUSK_CMAKE" -S "$root/tools/rhash-cli" -B "$build" -G Ninja \
  -DCMAKE_MAKE_PROGRAM="$ANDROID_NINJA"
CARGO_HOME="$cache" "$DUSK_CMAKE" --build "$build" --parallel 4
ctest --test-dir "$build" --output-on-failure

printf '%s\n' 'rhash reproducibility test: passed'
