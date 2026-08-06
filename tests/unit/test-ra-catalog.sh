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

temporary=$(mktemp -d "${TMPDIR:-/tmp}/dusk-ra-catalog-main.XXXXXX")
trap 'rm -rf -- "$temporary"' EXIT
mkdir -p "$temporary/run"
if (cd "$temporary/run" && "$binary" >"$temporary/stdout" 2>"$temporary/stderr"); then
  printf '%s\n' 'ra-catalog test: missing credential accepted' >&2
  exit 1
fi
[[ ! -s "$temporary/stdout" && "$( <"$temporary/stderr")" == 'ra-catalog: credential' ]] ||
  { printf '%s\n' 'ra-catalog test: missing credential category' >&2; exit 1; }
for output in ra-game-3934.json achievement-catalog.md core-mapping-stubs.yaml catalog-diff.patch; do
  [[ ! -e "$temporary/run/generated/$output" && ! -L "$temporary/run/generated/$output" ]] ||
    { printf '%s\n' 'ra-catalog test: missing credential created output' >&2; exit 1; }
done
printf '%s\n' 'ra-catalog tests: passed'
