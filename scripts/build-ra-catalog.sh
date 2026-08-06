#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
rcheevos="$root/third_party/rcheevos"
readonly rcheevos_commit=2ad0b8672f68a48148620164510b963039e49eb1
readonly rcheevos_tag_object=7572a3b86e7dac4b2f053f4a21b7793af093e97b

[[ "$(git -C "$rcheevos" rev-parse HEAD 2>/dev/null)" == "$rcheevos_commit" ]] ||
  { printf '%s\n' 'ra-catalog build: rcheevos HEAD' >&2; exit 1; }
[[ "$(git -C "$rcheevos" rev-parse refs/tags/v12.4.0 2>/dev/null)" == "$rcheevos_tag_object" ]] ||
  { printf '%s\n' 'ra-catalog build: rcheevos tag' >&2; exit 1; }
[[ "$(git -C "$rcheevos" rev-parse 'refs/tags/v12.4.0^{}' 2>/dev/null)" == "$rcheevos_commit" ]] ||
  { printf '%s\n' 'ra-catalog build: rcheevos tag peel' >&2; exit 1; }
if ! rcheevos_status=$(git -C "$rcheevos" status --porcelain=v1 --untracked-files=all 2>/dev/null); then
  printf '%s\n' 'ra-catalog build: rcheevos status' >&2
  exit 1
fi
[[ -z "$rcheevos_status" ]] ||
  { printf '%s\n' 'ra-catalog build: rcheevos dirty' >&2; exit 1; }

build="$root/tools/ra-catalog/build"
# shellcheck source=env-android.sh
source "$root/scripts/env-android.sh"
"$DUSK_CMAKE" -S "$root/tools/ra-catalog" -B "$build" -G Ninja \
  -DCMAKE_MAKE_PROGRAM="$ANDROID_NINJA" -DCMAKE_BUILD_TYPE=Release
"$DUSK_CMAKE" --build "$build" --parallel 4

binary="$build/ra-catalog"
forbidden_symbols='rc_api_(init|process)_(start_session|fetch_user_unlocks|ping|award_achievement|submit_lboard_entry)'
forbidden_strings='startsession|(^|[^[:alpha:]])unlocks([^[:alpha:]]|$)|(^|[^[:alpha:]])ping([^[:alpha:]]|$)|awardachievement|submitlbentry'
test_hook_names='(_for_test|DUSK_RA_CATALOG_TESTING|cleanup_events|install_failure)'
if nm "$binary" | LC_ALL=C grep -Eqi "$forbidden_symbols" ||
  strings "$binary" | LC_ALL=C grep -Eqi "$forbidden_strings" ||
  nm "$binary" | LC_ALL=C grep -Eqi "$test_hook_names" ||
  strings "$binary" | LC_ALL=C grep -Eqi "$test_hook_names"; then
  printf '%s\n' 'ra-catalog build: forbidden protocol code detected' >&2
  exit 1
fi
printf '%s\n' 'ra-catalog build: passed'
