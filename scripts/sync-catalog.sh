#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
"$root/scripts/build-ra-catalog.sh"
cd "$root"
exec "$root/tools/ra-catalog/build/ra-catalog"
