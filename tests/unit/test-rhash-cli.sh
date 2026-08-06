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

fail() {
  printf '%s\n' "rhash-cli test: $1" >&2
  exit 1
}

assert_eq() {
  [[ "$1" == "$2" ]] || fail "$3"
}

assert_status() {
  [[ "$status" -eq "$1" ]] || fail "$2"
}

assert_file_contains() {
  rg -Fq -- "$2" "$1" || fail "$3"
}

run_cli() {
  local stem=$1
  shift
  set +e
  "$cli" "$@" >"$scratch/$stem.out" 2>"$scratch/$stem.err"
  status=$?
  set -e
}

write_path_file() {
  local path_file=$1 target=$2 mode=$3
  printf '%s' "$target" >"$path_file" || fail 'could not write private path fixture'
  chmod "$mode" "$path_file" || fail 'could not set private path fixture mode'
}

"$disc_test" || fail 'logical-disc sticky failure test failed'

python3 - "$scratch/gz.iso" "$scratch/other.iso" "$scratch/bad.iso" <<'PY'
import sys

def fixture(path, game_id):
    image = bytearray(0x5000)
    image[:6] = game_id.encode("ascii")
    image[0x1C:0x20] = bytes((0xC2, 0x33, 0x9F, 0x3D))
    image[0x420:0x424] = (0x3000).to_bytes(4, "big")
    image[0x3000:0x3004] = (0x4000).to_bytes(4, "big")
    image[0x3090:0x3094] = (23).to_bytes(4, "big")
    for index in range(23):
        image[0x4000 + index] = (index * 17 + 3) & 0xFF
    open(path, "wb").write(image)

fixture(sys.argv[1], "GZ2E01")
fixture(sys.argv[2], "GALE01")
open(sys.argv[3], "wb").write(b"not-a-disc")
PY

expected_empty='{"schema":"dusk.rhash-cli.v1","console":"GameCube","disc_id":null,"ra_hash":null,"supported":false}'
gz_path="$scratch/gz.path"
other_path="$scratch/other.path"
bad_path="$scratch/bad.path"
write_path_file "$gz_path" "$scratch/gz.iso" 600
write_path_file "$other_path" "$scratch/other.iso" 600
write_path_file "$bad_path" "$scratch/bad.iso" 600

run_cli expected-unknown --console gamecube --input-path-file "$gz_path"
assert_status 2 'expected GameCube fixture did not return exit 2'
assert_file_contains "$scratch/expected-unknown.out" '"disc_id":"GZ2E01"' 'exit 2 identity missing'
assert_file_contains "$scratch/expected-unknown.out" '"supported":false' 'exit 2 support state missing'

run_cli other-game --console gamecube --input-path-file "$other_path"
assert_status 3 'other GameCube fixture did not return exit 3'
assert_file_contains "$scratch/other-game.out" '"disc_id":"GALE01"' 'exit 3 identity missing'

run_cli format --console gamecube --input-path-file "$bad_path"
assert_status 4 'invalid fixture did not return exit 4'
assert_eq "$(cat "$scratch/format.out")" "$expected_empty" 'exit 4 JSON was not redacted'
assert_eq "$(cat "$scratch/format.err")" 'rhash-cli: input' 'exit 4 stderr was not category-only'

run_cli missing --console gamecube
assert_status 64 'missing input did not return exit 64'
assert_eq "$(cat "$scratch/missing.out")" "$expected_empty" 'exit 64 JSON was not redacted'
assert_eq "$(cat "$scratch/missing.err")" 'rhash-cli: args' 'exit 64 stderr was not category-only'

run_cli duplicate-console --console gamecube --console gamecube --input-path-file "$gz_path"
assert_status 64 'duplicate console was accepted'
run_cli invalid-replaced-console --console invalid --console gamecube --input-path-file "$gz_path"
assert_status 64 'invalid console replaced by valid console was accepted'
run_cli mixed-input --console gamecube --input "$scratch/gz.iso" --input-path-file "$gz_path"
assert_status 64 'mixed input options were accepted'
run_cli duplicate-input --console gamecube --input-path-file "$gz_path" --input-path-file "$gz_path"
assert_status 64 'duplicate input option was accepted'

wrong_mode="$scratch/wrong-mode.path"
write_path_file "$wrong_mode" "$scratch/gz.iso" 644
run_cli wrong-mode --console gamecube --input-path-file "$wrong_mode"
assert_status 64 'non-0600 private input file was accepted'

symlink_path="$scratch/symlink.path"
ln -s "$gz_path" "$symlink_path"
run_cli symlink --console gamecube --input-path-file "$symlink_path"
assert_status 64 'symlink private input file was accepted'

newline_path="$scratch/newline.path"
printf '%s\n' "$scratch/gz.iso" >"$newline_path"
chmod 600 "$newline_path"
run_cli newline --console gamecube --input-path-file "$newline_path"
assert_status 64 'newline private input file was accepted'

nul_path="$scratch/nul.path"
python3 - "$nul_path" "$scratch/gz.iso" <<'PY'
import sys
open(sys.argv[1], "wb").write(sys.argv[2].encode() + b"\0")
PY
chmod 600 "$nul_path"
run_cli nul --console gamecube --input-path-file "$nul_path"
assert_status 64 'NUL private input file was accepted'

run_cli approved --console gamecube --input-path-file "$root/.state/private/disc-path"
assert_status 0 'approved private path did not return exit 0'
assert_eq "$(cat "$scratch/approved.out")" \
  '{"schema":"dusk.rhash-cli.v1","console":"GameCube","disc_id":"GZ2E01","ra_hash":"0d02d0c796d09d6df9109ffba0dca877","supported":true}' \
  'approved private path identity mismatch'
if rg -Fq 'secret-title.ciso' "$scratch"/*.out "$scratch"/*.err; then
  fail 'CLI output exposed a private basename'
fi

fake_cli="$scratch/fake-rhash-cli"
cat >"$fake_cli" <<'EOF'
#!/usr/bin/env bash
set -Eeuo pipefail
[[ "$1" == --console && "$2" == gamecube && "$3" == --input-path-file ]] || exit 97
[[ "$4" != *.iso && "$4" != *.ciso && "$4" != *.rvz ]] || exit 98
input=$(<"$4")
case "${input##*/}" in
  other.iso)
    printf '%s\n' '{"schema":"dusk.rhash-cli.v1","console":"GameCube","disc_id":"GALE01","ra_hash":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","supported":false}'
    exit 3
    ;;
  unknown.iso|ignored.iso)
    printf '%s\n' '{"schema":"dusk.rhash-cli.v1","console":"GameCube","disc_id":"GZ2E01","ra_hash":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","supported":false}'
    exit 2
    ;;
  *)
    printf '%s\n' '{"schema":"dusk.rhash-cli.v1","console":"GameCube","disc_id":"GZ2E01","ra_hash":"0d02d0c796d09d6df9109ffba0dca877","supported":true}'
    ;;
esac
EOF
chmod 700 "$fake_cli"

selection_root="$scratch/selection"
mkdir -p "$selection_root/one/two" "$selection_root/one/two/three"
touch "$selection_root/one/two/a.iso" "$selection_root/one/two/z.ciso"
touch "$selection_root/one/two/other.iso" "$selection_root/one/two/three/ignored.iso"
DUSK_ROOT="$selection_root" RHASH_CLI="$fake_cli" "$selector" ||
  fail 'selector rejected relevant supported identity'
assert_eq "$(cat "$selection_root/.state/private/disc-path")" "$selection_root/one/two/a.iso" \
  'selector did not accept depth 3 ISO preference'
assert_eq "$(stat -f '%Lp' "$selection_root/.state/private/disc-path")" 600 \
  'selector private path mode is not 0600'
assert_file_contains "$selection_root/.state/disc-identity.json" '"disc_id":"GZ2E01"' \
  'selector redacted identity missing'

conflict_root="$scratch/conflict"
mkdir -p "$conflict_root"
touch "$conflict_root/good.iso" "$conflict_root/unknown.iso"
if DUSK_ROOT="$conflict_root" RHASH_CLI="$fake_cli" "$selector" >/dev/null 2>"$scratch/conflict.err"; then
  fail 'selector accepted conflicting GZ2E01 identities'
fi
assert_eq "$(cat "$scratch/conflict.err")" 'disc-selector: selection' \
  'selector conflict diagnostics leaked detail'
[[ ! -e "$conflict_root/.state/private/disc-path" ]] ||
  fail 'selector wrote a path after relevant identity conflict'

printf '%s\n' 'rhash-cli tests: passed'
