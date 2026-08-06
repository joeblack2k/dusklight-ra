#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
# shellcheck source=env-android.sh
source "$root/scripts/env-android.sh"

"$DUSK_CMAKE" -S "$root/tools/rhash-cli" -B "$root/tools/rhash-cli/build" -G Ninja \
  -DCMAKE_MAKE_PROGRAM="$ANDROID_NINJA"
"$DUSK_CMAKE" --build "$root/tools/rhash-cli/build" --parallel 4
