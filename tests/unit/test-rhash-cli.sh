#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)
cli=${1:?rhash-cli path required}
disc_test=${2:?rhash-disc-test path required}
selector="$root/scripts/select-disc.sh"
scratch=$(mktemp -d "${TMPDIR:-/tmp}/dusk-rhash-test.XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT

"$disc_test"

run_cli() {
  local stem=$1
  shift
  set +e
  "$cli" "$@" >"$scratch/$stem.out" 2>"$scratch/$stem.err"
  status=$?
  set -e
}

expected_empty='{"schema":"dusk.rhash-cli.v1","console":"GameCube","disc_id":null,"ra_hash":null,"supported":false}'
run_cli args --console gamecube
[[ "$status" -eq 64 ]]
[[ "$(cat "$scratch/args.out")" == "$expected_empty" ]]
[[ "$(cat "$scratch/args.err")" == 'rhash-cli: args' ]]

private_path="$scratch/private-path"
printf '%s\n' '/not/a/real/secret-title.ciso' >"$private_path"
chmod 600 "$private_path"
run_cli private --console gamecube --input-path-file "$private_path"
[[ "$status" -eq 4 ]]
[[ "$(cat "$scratch/private.out")" == "$expected_empty" ]]
[[ "$(cat "$scratch/private.err")" == 'rhash-cli: input' ]]
if rg -Fq 'secret-title.ciso' "$scratch/private.out" "$scratch/private.err"; then
  exit 1
fi

fake_cli="$scratch/fake-rhash-cli"
cat >"$fake_cli" <<'EOF'
#!/usr/bin/env bash
set -Eeuo pipefail
input=${4:?}
case "${input##*/}" in
  other.iso)
    printf '%s\n' '{"schema":"dusk.rhash-cli.v1","console":"GameCube","disc_id":"GALE01","ra_hash":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","supported":false}'
    exit 3
    ;;
  *)
    printf '%s\n' '{"schema":"dusk.rhash-cli.v1","console":"GameCube","disc_id":"GZ2E01","ra_hash":"0d02d0c796d09d6df9109ffba0dca877","supported":true}'
    ;;
esac
EOF
chmod 700 "$fake_cli"

selection_root="$scratch/selection"
mkdir -p "$selection_root/one" "$selection_root/two"
touch "$selection_root/one/z.rvz" "$selection_root/one/a.ciso" "$selection_root/two/b.iso"
DUSK_ROOT="$selection_root" RHASH_CLI="$fake_cli" "$selector"
[[ "$(cat "$selection_root/.state/private/disc-path")" == "$selection_root/two/b.iso" ]]
[[ "$(stat -f '%Lp' "$selection_root/.state/private/disc-path")" == 600 ]]
[[ "$(cat "$selection_root/.state/disc-identity.json")" == *'"disc_id":"GZ2E01"'* ]]

disagreement_root="$scratch/disagreement"
mkdir -p "$disagreement_root"
touch "$disagreement_root/good.iso" "$disagreement_root/other.iso"
if DUSK_ROOT="$disagreement_root" RHASH_CLI="$fake_cli" "$selector" >/dev/null 2>"$scratch/disagreement.err"; then
  exit 1
fi
[[ "$(cat "$scratch/disagreement.err")" == 'disc-selector: selection' ]]
[[ ! -e "$disagreement_root/.state/private/disc-path" ]]

printf '%s\n' 'rhash-cli tests: passed'
