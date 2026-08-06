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

expect_fail() {
  if "$@" >/dev/null 2>&1; then
    printf '%s\n' 'expected secret scanner failure' >&2
    exit 1
  fi
}

expect_private_failure() {
  local token=$1
  local private_path=$2
  shift 2
  local stderr_file="$temporary/scanner-stderr"
  if "$@" >/dev/null 2>"$stderr_file"; then
    printf '%s\n' 'expected secret scanner failure' >&2
    exit 1
  fi
  if LC_ALL=C grep -Fq -- "$token" "$stderr_file" ||
    LC_ALL=C grep -Fq -- "$private_path" "$stderr_file"; then
    printf '%s\n' 'secret scanner leaked synthetic test data' >&2
    exit 1
  fi
}

printf '%s\n' \
  'RetroAchievements user: VUL_HIER_DE_GEBRUIKERSNAAM_IN' \
  'pass: VUL_HIER_HET_WACHTWOORD_IN' > safe.txt
printf '%s\n' 'safe target' > type-target.txt
printf '%s\n' 'safe type' > type-change.txt
git add .gitignore safe.txt type-target.txt type-change.txt
git commit -qm 'safe baseline'
expect_pass ./scripts/check-no-secrets.sh --tree

unusual_path=$'unusual name\nwith tab\tand spaces.txt'
printf '%s\n' 'pass: VUL_HIER_HET_WACHTWOORD_IN' > "$unusual_path"
git add -- "$unusual_path"
expect_pass ./scripts/check-no-secrets.sh --staged
git commit -qm 'unusual filename'

printf '%s\n' 'pass: synthetic-test-password' > credential.txt
git add credential.txt
expect_fail ./scripts/check-no-secrets.sh --staged
git rm -q --cached -- credential.txt
rm credential.txt

synthetic_token='12345678901234567890123456789012'
private_path=$'private synthetic\nfilename.txt'
printf '%s\n' "https://retroachievements.org/API/API_Login.php?t=$synthetic_token" > "$private_path"
git add -- "$private_path"
expect_private_failure "$synthetic_token" "$private_path" ./scripts/check-no-secrets.sh --staged
git commit -qm 'synthetic token fixture'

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
git commit -qm 'tree secret fixture'
expect_fail ./scripts/check-no-secrets.sh --tree

rm type-change.txt
ln -s type-target.txt type-change.txt
git add -A -- type-change.txt
expect_fail ./scripts/check-no-secrets.sh --staged
git commit -qm 'type change fixture'

mkdir -p artifacts archive-content
printf '%s\n' "pass: $synthetic_token" > archive-content/payload.txt
(cd archive-content && zip -q -Z deflate ../artifacts/compressed-secret.zip payload.txt)
rm -rf archive-content
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm artifacts/compressed-secret.zip

mkdir -p archive-private/docs
printf '%s\n' 'pass: VUL_HIER_HET_WACHTWOORD_IN' > archive-private/docs/ra.md
(cd archive-private && zip -q ../artifacts/private-entry.zip docs/ra.md)
rm -rf archive-private
expect_fail ./scripts/check-no-secrets.sh --artifacts
rm artifacts/private-entry.zip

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

printf '%s\n' 'check-no-secrets tests: passed'
