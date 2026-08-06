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

printf '%s\n' \
  'RetroAchievements user: VUL_HIER_DE_GEBRUIKERSNAAM_IN' \
  'pass: VUL_HIER_HET_WACHTWOORD_IN' > safe.txt
git add safe.txt
expect_pass ./scripts/check-no-secrets.sh --staged --tree

printf '%s\n' 'pass: synthetic-test-password' > credential.txt
git add credential.txt
expect_fail ./scripts/check-no-secrets.sh --staged
git rm -q --cached -- credential.txt
rm credential.txt

printf '%s\n' 'https://retroachievements.org/API/API_Login.php?t=12345678901234567890123456789012' > token.txt
git add token.txt
expect_fail ./scripts/check-no-secrets.sh --staged
git rm -q --cached -- token.txt
rm token.txt

mkdir -p nested
: > nested/disc.rvz
git add nested/disc.rvz
expect_fail ./scripts/check-no-secrets.sh --staged
git rm -q --cached -- nested/disc.rvz
rm -rf nested

: > release.keystore
git add release.keystore
expect_fail ./scripts/check-no-secrets.sh --staged

printf '%s\n' 'check-no-secrets tests: passed'
