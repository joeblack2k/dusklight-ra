#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)
# shellcheck source=../../scripts/bootstrap.sh
source "$root/scripts/bootstrap.sh"

[[ "$DUSKLIGHT_M3A_COMMIT" == '1ab2d03e3c1946f3768fc0c836376ef1af0c1b86' ]]
[[ "$DUSKLIGHT_M3A_BRANCH" == 'feature/host-services-v1' ]]
[[ "$DUSKLIGHT_M3B_COMMIT" == '13bf0618864d03eb080120c542ea29d38fc990bc' ]]
[[ "$DUSKLIGHT_M3B_BRANCH" == 'feature/host-services-v1' ]]
[[ "$DUSKLIGHT_M3C_COMMIT" == "$(git -C "$root/src/dusklight" rev-parse HEAD)" ]]
[[ "$DUSKLIGHT_M3C_BRANCH" == 'feature/host-services-v1' ]]
[[ "$M3C_PERSISTENT_STORAGE_SERVICE_ID" == 'dev.twilitrealm.dusklight.persistent_storage' ]]
[[ "$M3C_PERSISTENT_STORAGE_QUOTA_MAX" == 16777216 ]]
[[ "$M3C_PERSISTENT_STORAGE_QUOTA_FILES" == 256 ]]

m3c_lock=$(write_m3c_lock_fields)
for field in \
  "DUSKLIGHT_M3C_COMMIT=$DUSKLIGHT_M3C_COMMIT" \
  "DUSKLIGHT_M3C_BRANCH=$DUSKLIGHT_M3C_BRANCH" \
  "M3C_PERSISTENT_STORAGE_SERVICE_ID=$M3C_PERSISTENT_STORAGE_SERVICE_ID" \
  "M3C_PERSISTENT_STORAGE_SERVICE_VERSION=$M3C_PERSISTENT_STORAGE_SERVICE_VERSION" \
  "M3C_PERSISTENT_STORAGE_PATH_MAX=$M3C_PERSISTENT_STORAGE_PATH_MAX" \
  "M3C_PERSISTENT_STORAGE_SEGMENT_MAX=$M3C_PERSISTENT_STORAGE_SEGMENT_MAX" \
  "M3C_PERSISTENT_STORAGE_FILE_MAX=$M3C_PERSISTENT_STORAGE_FILE_MAX" \
  "M3C_PERSISTENT_STORAGE_QUOTA_MAX=$M3C_PERSISTENT_STORAGE_QUOTA_MAX" \
  "M3C_PERSISTENT_STORAGE_QUOTA_FILES=$M3C_PERSISTENT_STORAGE_QUOTA_FILES" \
  "M3C_HOSTSERVICES_CTEST_CONFIGS=$M3C_HOSTSERVICES_CTEST_CONFIGS"; do
  [[ "$m3c_lock" == *"$field"* ]]
  grep -Fxq "$field" "$root/versions.lock"
done

scratch=$(mktemp -d "${TMPDIR:-/tmp}/dusk-bootstrap-test.XXXXXX")
trap 'rm -rf "$scratch"' EXIT

init_repo() {
  local repository=$1
  git init -q "$repository"
  git -C "$repository" config user.name 'M0B Test'
  git -C "$repository" config user.email 'm0b-test@example.invalid'
}

commit_file() {
  local repository=$1 path=$2 content=$3
  printf '%s\n' "$content" >"$repository/$path"
  git -C "$repository" add "$path"
  git -C "$repository" commit -qm "$content"
  git -C "$repository" rev-parse HEAD
}

expect_failure() {
  local expected=$1
  shift
  local output status
  set +e
  output=$("$@" 2>&1)
  status=$?
  set -e
  [[ "$status" -ne 0 && "$output" == *"$expected"* ]]
}

verify_dusklight_offline "$root/src/dusklight"
sync_dusklight "$root/src/dusklight"
wrong_dusklight="$scratch/wrong-dusklight"
init_repo "$wrong_dusklight"
commit_file "$wrong_dusklight" state.txt wrong >/dev/null
expect_failure 'accepted pins' verify_dusklight_offline "$wrong_dusklight"

unborn_checkout="$scratch/unborn-checkout"
init_repo "$unborn_checkout"
set +e
(
  prepare_checkout() {
    printf '%s\n' 'prepare_checkout_reached'
    exit 42
  }
  sync_dusklight "$unborn_checkout"
) >"$scratch/unborn-checkout.out" 2>&1
unborn_status=$?
set -e
[[ "$unborn_status" == 42 ]]
[[ "$(cat "$scratch/unborn-checkout.out")" == *prepare_checkout_reached* ]]

top="$scratch/top"
init_repo "$top"
top_expected=$(commit_file "$top" state.txt expected)
commit_file "$top" state.txt wrong >/dev/null
top_before=$(git -C "$top" rev-parse HEAD)
expect_failure 'HEAD differs from its pin' \
  preflight_checkout "$top" "$top_expected" test-top
[[ "$(git -C "$top" rev-parse HEAD)" == "$top_before" ]]

branch="$scratch/branch"
init_repo "$branch"
branch_expected=$(commit_file "$branch" state.txt expected)
branch_wrong=$(commit_file "$branch" state.txt wrong)
git -C "$branch" checkout -q --detach "$branch_expected"
git -C "$branch" branch -f baseline "$branch_wrong"
expect_failure 'branch baseline differs from its pin' \
  preflight_checkout "$branch" "$branch_expected" test-branch baseline
[[ "$(git -C "$branch" rev-parse refs/heads/baseline)" == "$branch_wrong" ]]

leaf="$scratch/leaf"
init_repo "$leaf"
commit_file "$leaf" leaf.txt expected >/dev/null

middle="$scratch/middle"
init_repo "$middle"
commit_file "$middle" middle.txt middle >/dev/null
git -C "$middle" -c protocol.file.allow=always submodule add -q "$leaf" nested/leaf
git -C "$middle" commit -qm 'add nested leaf'

super="$scratch/super"
init_repo "$super"
commit_file "$super" super.txt super >/dev/null
git -C "$super" -c protocol.file.allow=always submodule add -q "$middle" deps/middle
git -C "$super" commit -qm 'add middle'
git -C "$super" -c protocol.file.allow=always submodule update -q --init --recursive
nested="$super/deps/middle/nested/leaf"
git -C "$nested" config user.name 'M0B Test'
git -C "$nested" config user.email 'm0b-test@example.invalid'
printf '%s\n' 'local commit' >"$nested/leaf.txt"
git -C "$nested" add leaf.txt
git -C "$nested" commit -qm 'detached local commit'
nested_before=$(git -C "$nested" rev-parse HEAD)
expect_failure 'HEAD differs from its pin' preflight_existing_submodules "$super"
[[ "$(git -C "$nested" rev-parse HEAD)" == "$nested_before" ]]

lock="$scratch/lock"
init_repo "$lock"
commit_file "$lock" versions.lock original >/dev/null
printf '%s\n' dirty >>"$lock/versions.lock"
dirty_before=$(shasum -a 256 "$lock/versions.lock" | awk '{print $1}')
expect_failure 'tracked changes' preflight_lock "$lock"
[[ "$(shasum -a 256 "$lock/versions.lock" | awk '{print $1}')" == "$dirty_before" ]]

git -C "$lock" restore versions.lock
printf '%s\n' staged >>"$lock/versions.lock"
git -C "$lock" add versions.lock
staged_before=$(git -C "$lock" rev-parse :versions.lock)
expect_failure 'staged changes' preflight_lock "$lock"
[[ "$(git -C "$lock" rev-parse :versions.lock)" == "$staged_before" ]]

conflict="$scratch/conflict"
init_repo "$conflict"
printf '%s\n' untracked >"$conflict/versions.lock"
conflict_before=$(shasum -a 256 "$conflict/versions.lock" | awk '{print $1}')
expect_failure 'untracked conflict' preflight_lock "$conflict"
[[ "$(shasum -a 256 "$conflict/versions.lock" | awk '{print $1}')" == "$conflict_before" ]]

printf '%s\n' 'bootstrap guard tests: passed'
