#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=${DUSK_ROOT:-$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)}
cli=${RHASH_CLI:-"$root/tools/rhash-cli/build/rhash-cli"}
probe_path=

cleanup_probe() {
  [[ -z "$probe_path" ]] || rm -f -- "$probe_path"
  probe_path=
}
trap cleanup_probe EXIT

fail() {
  printf '%s\n' 'disc-selector: selection' >&2
  exit 4
}

probe() {
  local candidate=$1 output status
  cleanup_probe
  mkdir -p -- "$root/.state/private"
  chmod 700 "$root/.state/private"
  probe_path=$(mktemp "$root/.state/private/disc-probe.XXXXXX") || return 1
  chmod 600 "$probe_path"
  if ! printf '%s' "$candidate" >"$probe_path"; then
    cleanup_probe
    return 1
  fi
  set +e
  output=$("$cli" --console gamecube --input-path-file "$probe_path" 2>/dev/null)
  status=$?
  set -e
  cleanup_probe
  python3 - "$status" "$output" <<'PY'
import json
import sys

try:
    status = int(sys.argv[1])
    value = json.loads(sys.argv[2])
    disc_id = value["disc_id"]
    ra_hash = value["ra_hash"]
    supported = value["supported"]
    if status == 3:
        raise ValueError
    if (status not in (0, 2) or value["schema"] != "dusk.rhash-cli.v1" or
            value["console"] != "GameCube" or not isinstance(disc_id, str) or
            not isinstance(ra_hash, str) or not isinstance(supported, bool)):
        raise ValueError
    if disc_id != "GZ2E01" or len(ra_hash) != 32:
        raise ValueError
    if status == 0 and (not supported or ra_hash != "0d02d0c796d09d6df9109ffba0dca877"):
        raise ValueError
    if status == 2 and supported:
        raise ValueError
    print(f"{status}|{disc_id}|{ra_hash}|{str(supported).lower()}")
except (KeyError, TypeError, ValueError, json.JSONDecodeError):
    pass
PY
}

priority() {
  case "${1##*.}" in
    iso|ISO) printf '%s\n' 0 ;;
    ciso|CISO) printf '%s\n' 1 ;;
    rvz|RVZ) printf '%s\n' 2 ;;
    *) return 1 ;;
  esac
}

declare -a candidates=()
while IFS= read -r -d '' candidate; do
  candidates+=("$candidate")
done < <(find "$root" -mindepth 1 -maxdepth 3 -type f \
  \( -iname '*.iso' -o -iname '*.ciso' -o -iname '*.rvz' \) -print0)

identity=
chosen=
chosen_priority=99
for candidate in "${candidates[@]}"; do
  result=$(probe "$candidate")
  [[ -n "$result" ]] || continue
  IFS='|' read -r status disc_id ra_hash supported <<<"$result"
  current_identity="$disc_id|$ra_hash"
  if [[ -n "$identity" && "$identity" != "$current_identity" ]]; then
    fail
  fi
  identity=$current_identity
  [[ "$status" -eq 0 && "$supported" == true ]] || continue

  candidate_priority=$(priority "$candidate") || fail
  if [[ -z "$chosen" || "$candidate_priority" -lt "$chosen_priority" ||
        ( "$candidate_priority" -eq "$chosen_priority" && "$candidate" < "$chosen" ) ]]; then
    chosen=$candidate
    chosen_priority=$candidate_priority
  fi
done

[[ -n "$chosen" && -n "$identity" ]] || fail
IFS='|' read -r disc_id ra_hash <<<"$identity"
mkdir -p -- "$root/.state/private"
chmod 700 "$root/.state/private"
private_temp=$(mktemp "$root/.state/private/disc-path.XXXXXX") || fail
identity_temp=$(mktemp "$root/.state/disc-identity.json.XXXXXX") || {
  rm -f -- "$private_temp"
  fail
}
printf '%s' "$chosen" >"$private_temp"
chmod 600 "$private_temp"
printf '{"schema":"dusk.rhash-cli.v1","console":"GameCube","disc_id":"%s","ra_hash":"%s","supported":true}\n' \
  "$disc_id" "$ra_hash" >"$identity_temp"
chmod 644 "$identity_temp"
mv -f -- "$private_temp" "$root/.state/private/disc-path"
mv -f -- "$identity_temp" "$root/.state/disc-identity.json"
