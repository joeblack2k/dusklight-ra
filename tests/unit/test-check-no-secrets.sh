#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)
scanner="$root/scripts/check-no-secrets.sh"
temporary=$(mktemp -d "${TMPDIR:-/tmp}/dusk-secret-test.XXXXXX")
trap 'rm -rf -- "$temporary"' EXIT

mkdir -p "$temporary/scripts"
cp "$scanner" "$temporary/scripts/check-no-secrets.sh"
cp "$root/.gitignore" "$temporary/.gitignore"
chmod +x "$temporary/scripts/check-no-secrets.sh"
cd "$temporary"
git init -q
git config user.name 'Dusk secret test'
git config user.email 'dusk-secret-test@example.invalid'

expect_pass() {
  "$@" >/dev/null
}

synthetic_token='12345678901234567890123456789012'
private_path=$'private synthetic\nfilename.txt'

expect_fail() {
  local stderr_file="$temporary/scanner-stderr"
  local line
  local lines=0
  if "$@" >/dev/null 2>"$stderr_file"; then
    printf '%s\n' 'expected secret scanner failure' >&2
    exit 1
  fi
  if LC_ALL=C grep -Fq -- "$synthetic_token" "$stderr_file" ||
    LC_ALL=C grep -Fq -- "$private_path" "$stderr_file"; then
    printf '%s\n' 'secret scanner leaked synthetic test data' >&2
    exit 1
  fi
  while IFS= read -r line || [[ -n "$line" ]]; do
    lines=$((lines + 1))
    if [[ "$line" != 'secret scan: blocked category: '* ]]; then
      printf '%s\n' 'secret scanner emitted non-category diagnostics' >&2
      exit 1
    fi
  done < "$stderr_file"
  if [[ "$lines" -eq 0 ]]; then
    printf '%s\n' 'secret scanner emitted no failure category' >&2
    exit 1
  fi
}

write_archive() {
  local archive=$1
  local member=$2
  local content=$3
  ZIP_MEMBER=$member ZIP_CONTENT=$content python3 - "$archive" <<'PY'
import os
import sys
import zipfile

with zipfile.ZipFile(sys.argv[1], "w", compression=zipfile.ZIP_DEFLATED) as archive:
    archive.writestr(os.environ["ZIP_MEMBER"], os.environ["ZIP_CONTENT"].encode())
PY
}

write_raw_nul_archive() {
  python3 - "$1" <<'PY'
import sys
import zipfile

path = sys.argv[1]
original = b"rawXnul.txt"
crafted = b"raw\0nul.txt"
with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
    archive.writestr(original.decode(), b"safe")
data = bytearray(open(path, "rb").read())
if data.count(original) != 2:
    raise SystemExit(1)
data = data.replace(original, crafted)
with open(path, "wb") as output:
    output.write(data)
with zipfile.ZipFile(path) as archive:
    info = archive.infolist()[0]
    if "\0" not in info.orig_filename or "\0" in info.filename:
        raise SystemExit(1)
PY
}

write_large_archive() {
  python3 - "$1" <<'PY'
import sys
import zipfile

chunk = b"\0" * (1024 * 1024)
with zipfile.ZipFile(sys.argv[1], "w", compression=zipfile.ZIP_DEFLATED) as archive:
    with archive.open("large.bin", "w") as member:
        for _ in range(65):
            member.write(chunk)
PY
}

printf '%s\n' \
  'RetroAchievements user: VUL_HIER_DE_GEBRUIKERSNAAM_IN' \
  'pass: VUL_HIER_HET_WACHTWOORD_IN' > safe.txt
printf '%s\n' 'safe target' > type-target.txt
printf '%s\n' 'safe type' > type-change.txt
git add .gitignore safe.txt type-target.txt type-change.txt
git commit -qm 'safe baseline'
expect_pass ./scripts/check-no-secrets.sh --tree

mkdir "$temporary/failing-bin"
printf '%s\n' \
  '#!/usr/bin/env bash' \
  'printf "%s\n" "${LEAK_TOKEN:-}" "${LEAK_PATH:-}" >&2' \
  'exit 42' > "$temporary/failing-bin/awk"
chmod +x "$temporary/failing-bin/awk"
LEAK_TOKEN="$synthetic_token" LEAK_PATH="$private_path" PATH="$temporary/failing-bin:$PATH" \
  expect_fail ./scripts/check-no-secrets.sh --tree

unusual_path=$'unusual name\nwith tab\tand spaces.txt'
printf '%s\n' 'pass: VUL_HIER_HET_WACHTWOORD_IN' > "$unusual_path"
git add -- "$unusual_path"
expect_pass ./scripts/check-no-secrets.sh --staged
LEAK_TOKEN="$synthetic_token" LEAK_PATH="$private_path" PATH="$temporary/failing-bin:$PATH" \
  expect_fail ./scripts/check-no-secrets.sh --staged
real_git=$(command -v git)
printf '%s\n' \
  '#!/usr/bin/env bash' \
  'if [[ "${FAIL_GIT_COMMAND:-}" == "${1:-}" ]]; then exit 42; fi' \
  "exec \"$real_git\" \"\$@\"" > "$temporary/failing-bin/git"
chmod +x "$temporary/failing-bin/git"
PATH="$temporary/failing-bin:$PATH" FAIL_GIT_COMMAND=diff \
  expect_fail ./scripts/check-no-secrets.sh --staged
PATH="$temporary/failing-bin:$PATH" FAIL_GIT_COMMAND=ls-files \
  expect_fail ./scripts/check-no-secrets.sh --tree
git commit -qm 'unusual filename'

printf '%s\n' 'pass: synthetic-test-password' > credential.txt
git add credential.txt
expect_fail ./scripts/check-no-secrets.sh --staged
git rm -q --cached -- credential.txt
rm credential.txt

printf '%s\n' "https://retroachievements.org/API/API_Login.php?t=$synthetic_token" > "$private_path"
git add -- "$private_path"
expect_fail ./scripts/check-no-secrets.sh --staged
git rm -q --cached -- "$private_path"
rm -- "$private_path"

mkdir -p nested
: > nested/disc.rvz
git add -f nested/disc.rvz
expect_fail ./scripts/check-no-secrets.sh --staged
git rm -q --cached -- nested/disc.rvz
rm -rf nested

: > release.keystore
git add -f release.keystore
expect_fail ./scripts/check-no-secrets.sh --staged
git rm -q --cached -- release.keystore
rm release.keystore

printf '%s\n' 'pass: synthetic-tree-secret' > tree-secret.txt
git add tree-secret.txt
expect_fail ./scripts/check-no-secrets.sh --tree
git rm -q --cached -- tree-secret.txt
rm tree-secret.txt

rm type-change.txt
ln -s type-target.txt type-change.txt
git add -A -- type-change.txt
expect_fail ./scripts/check-no-secrets.sh --staged
git rm -q --cached -- type-change.txt

mkdir -p src/dusklight third_party/rcheevos
git check-ignore -q src/dusklight/marker
git check-ignore -q third_party/rcheevos/marker

mkdir nested-checkout
git -C nested-checkout init -q
git -C nested-checkout config user.name 'Nested test'
git -C nested-checkout config user.email 'nested-test@example.invalid'
printf '%s\n' 'nested' > nested-checkout/safe.txt
git -C nested-checkout add safe.txt
git -C nested-checkout commit -qm 'nested baseline'
git add nested-checkout >/dev/null 2>&1
expect_fail ./scripts/check-no-secrets.sh --staged
git commit -qm 'gitlink fixture'
expect_fail ./scripts/check-no-secrets.sh --tree

mkdir artifacts
write_archive "$temporary/external-safe.zip" 'safe.txt' 'pass: VUL_HIER_HET_WACHTWOORD_IN'
ln -s ../external-safe.zip artifacts/archive-link.zip
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm artifacts/archive-link.zip "$temporary/external-safe.zip"

mkdir generated
printf '%s\n' "token=$synthetic_token" > generated/catalog.json
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm generated/catalog.json

mkdir -p logs/private device-captures/private
printf '%s\n' 'safe redacted log evidence' > logs/private/redacted.log
printf '%s\n' 'safe screenshot metadata' > device-captures/private/screenshot.txt
expect_pass ./scripts/check-no-secrets.sh --artifacts

write_archive logs/private/redacted.zip 'safe.txt' 'safe archive evidence'
expect_pass ./scripts/check-no-secrets.sh --artifacts
rm logs/private/redacted.zip

write_archive logs/private/private-entry.zip 'docs/ra.md' 'safe archive evidence'
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm logs/private/private-entry.zip

printf '%s\n' "token=$synthetic_token" > logs/private/secret.log
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm logs/private/secret.log

: > logs/private/release.keystore
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm logs/private/release.keystore

: > device-captures/private/disc.rvz
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm device-captures/private/disc.rvz

mkdir -p logs/private/.secrets logs/private/.state/private
printf '%s\n' 'safe nested secret path' > logs/private/.secrets/evidence.txt
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm -rf logs/private/.secrets

printf '%s\n' 'safe nested private state path' > logs/private/.state/private/evidence.txt
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm -rf logs/private/.state

mkdir -p logs/private/.git
printf '%s\n' 'safe nested git path' > logs/private/.git/evidence.txt
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm -rf logs/private/.git

printf '%s\n' 'safe symlink target' > evidence-target.txt
ln -s ../../evidence-target.txt logs/private/evidence-link.txt
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm logs/private/evidence-link.txt evidence-target.txt

printf '%s\n' 'safe tracked private evidence' > logs/private/tracked.log
git add -f logs/private/tracked.log
expect_fail ./scripts/check-no-secrets.sh --staged
git commit -qm 'tracked private evidence fixture'
expect_fail ./scripts/check-no-secrets.sh --tree
git rm -q --cached -- logs/private/tracked.log
rm logs/private/tracked.log

for extension in zip apk dusk; do
  archive="artifacts/compressed-secret.$extension"
  write_archive "$archive" 'payload.txt' "pass: $synthetic_token"
  expect_fail ./scripts/check-no-secrets.sh --artifacts
  rm -- "$archive"
done

weird_member=$'folder/*?[]\nexact.txt'
write_archive artifacts/unusual-members.zip "$weird_member" 'pass: VUL_HIER_HET_WACHTWOORD_IN'
expect_pass ./scripts/check-no-secrets.sh --artifacts
LEAK_TOKEN="$synthetic_token" LEAK_PATH="$private_path" PATH="$temporary/failing-bin:$PATH" \
  expect_fail ./scripts/check-no-secrets.sh --artifacts
rm artifacts/unusual-members.zip

write_archive artifacts/private-entry.zip 'docs/ra.md' 'pass: VUL_HIER_HET_WACHTWOORD_IN'
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm artifacts/private-entry.zip

write_archive artifacts/posix-traversal.zip '../escape.txt' 'safe'
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm artifacts/posix-traversal.zip

write_archive artifacts/windows-traversal.zip 'folder\..\escape.txt' 'safe'
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm artifacts/windows-traversal.zip

write_raw_nul_archive artifacts/raw-nul.zip
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm artifacts/raw-nul.zip

write_archive artifacts/backslash-private.zip 'docs\ra.md' 'safe'
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm artifacts/backslash-private.zip

write_archive artifacts/media-entry.zip 'game/disc.rvz' 'safe'
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm artifacts/media-entry.zip

write_large_archive artifacts/oversized.zip
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm artifacts/oversized.zip

printf '%s\n' 'not a zip archive' > artifacts/corrupt.zip
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm artifacts/corrupt.zip

printf '%s\n' 'check-no-secrets tests: passed'
