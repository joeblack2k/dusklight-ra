#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)
"$root/scripts/build-ra-catalog.sh"
ctest --test-dir "$root/tools/ra-catalog/build" --output-on-failure
"$root/tests/unit/test-build-ra-catalog.sh"

binary="$root/tools/ra-catalog/build/ra-catalog"
if "$binary" --forbidden >/dev/null 2>/dev/null; then
  printf '%s\n' 'ra-catalog test: production CLI accepted arguments' >&2
  exit 1
fi
printf '%s\n' 'ra-catalog tests: passed'
