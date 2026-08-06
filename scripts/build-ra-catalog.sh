#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
build="$root/tools/ra-catalog/build"
# shellcheck source=env-android.sh
source "$root/scripts/env-android.sh"
"$DUSK_CMAKE" -S "$root/tools/ra-catalog" -B "$build" -G Ninja \
  -DCMAKE_MAKE_PROGRAM="$ANDROID_NINJA" -DCMAKE_BUILD_TYPE=Release
"$DUSK_CMAKE" --build "$build" --parallel 4

binary="$build/ra-catalog"
forbidden_symbols='rc_api_(init|process)_(start_session|fetch_user_unlocks|ping|award_achievement|submit_lboard_entry)'
forbidden_strings='startsession|(^|[^[:alpha:]])unlocks([^[:alpha:]]|$)|(^|[^[:alpha:]])ping([^[:alpha:]]|$)|awardachievement|submitlbentry'
if nm "$binary" | LC_ALL=C grep -Eqi "$forbidden_symbols" ||
  strings "$binary" | LC_ALL=C grep -Eqi "$forbidden_strings"; then
  printf '%s\n' 'ra-catalog build: forbidden protocol code detected' >&2
  exit 1
fi
printf '%s\n' 'ra-catalog build: passed'
