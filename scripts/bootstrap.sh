#!/usr/bin/env bash

readonly DUSKLIGHT_URL=https://github.com/igawa6/dusklight.git
readonly DUSKLIGHT_UPSTREAM_URL=https://github.com/TwilitRealm/dusklight.git
readonly DUSKLIGHT_TAG=v1.4.1-ds-2.6
readonly DUSKLIGHT_COMMIT=0e181e7f201cdad2430b4c9a974984ee95d3078f
readonly DUSKLIGHT_BRANCH=baseline/v1.4.1-ds-2.6
readonly DUSKLIGHT_M1B_COMMIT=6616937e17dfcd81159c07131333c95de7447b4e
readonly DUSKLIGHT_M1B_BRANCH=feature/ra-development-package-v1
readonly DUSKLIGHT_M3A_COMMIT=1ab2d03e3c1946f3768fc0c836376ef1af0c1b86
readonly DUSKLIGHT_M3A_BRANCH=feature/host-services-v1
readonly DUSKLIGHT_M3B_COMMIT=13bf0618864d03eb080120c542ea29d38fc990bc
readonly DUSKLIGHT_M3B_BRANCH=feature/host-services-v1
readonly DUSKLIGHT_M3C_COMMIT=e07b33ffe50ab00031ccd6788b2de66539466857
readonly DUSKLIGHT_M3C_BRANCH=feature/host-services-v1
readonly M3C_PERSISTENT_STORAGE_SERVICE_ID=dev.twilitrealm.dusklight.persistent_storage
readonly M3C_PERSISTENT_STORAGE_SERVICE_VERSION=1.0
readonly M3C_PERSISTENT_STORAGE_PATH_MAX=240
readonly M3C_PERSISTENT_STORAGE_SEGMENT_MAX=64
readonly M3C_PERSISTENT_STORAGE_FILE_MAX=2097152
readonly M3C_PERSISTENT_STORAGE_QUOTA_MAX=16777216
readonly M3C_PERSISTENT_STORAGE_QUOTA_FILES=256
readonly M3C_HOSTSERVICES_CTEST_CONFIGS=default,Debug,Release
readonly RCHEEVOS_URL=https://github.com/RetroAchievements/rcheevos.git
readonly RCHEEVOS_TAG=v12.4.0
readonly RCHEEVOS_TAG_OBJECT=7572a3b86e7dac4b2f053f4a21b7793af093e97b
readonly RCHEEVOS_COMMIT=2ad0b8672f68a48148620164510b963039e49eb1
readonly NOD_URL=https://github.com/encounter/nod.git
readonly NOD_TAG=v2.0.0-alpha.10
readonly NOD_COMMIT=dc18d2ff129f05228b8510ea092d8b24c290a49a
readonly DUSK_REQUIRED_NDK_VERSION=29.0.14206865

fail() {
  printf 'bootstrap: %s\n' "$1" >&2
  exit 1
}

root_from_goal() {
  local candidate parent
  candidate=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
  while [[ "$candidate" != / ]]; do
    [[ -f "$candidate/docs/90-GOAL-PROMPT.md" ]] && {
      printf '%s\n' "$candidate"
      return 0
    }
    parent=$(dirname -- "$candidate")
    [[ "$parent" != "$candidate" ]] || break
    candidate=$parent
  done
  return 1
}

require_command() {
  command -v "$1" >/dev/null 2>&1 || fail "required command unavailable: $1"
}

is_git_checkout() {
  local repository=$1 actual expected
  expected=$(cd -- "$repository" && pwd -P) || return 1
  actual=$(git -C "$repository" rev-parse --show-toplevel 2>/dev/null) || return 1
  [[ "$actual" == "$expected" ]]
}

must_ignore() {
  git check-ignore -q --no-index -- "$1" ||
    fail "M0A ignore missing for $1"
}

set_remote() {
  local repository=$1 name=$2 url=$3 label=$4 actual
  actual=$(git -C "$repository" remote get-url "$name" 2>/dev/null || true)
  if [[ -z "$actual" ]]; then
    git -C "$repository" remote add "$name" "$url"
  elif [[ "$actual" != "$url" ]]; then
    fail "$label remote $name does not match its pinned URL"
  fi
}

checkout_must_be_clean() {
  local repository=$1 label=$2 ignore_submodules=${3:-none} state
  state=$(git -C "$repository" status --porcelain --untracked-files=all \
    --ignore-submodules="$ignore_submodules") ||
    fail "$label worktree state is unavailable"
  [[ -z "$state" ]] ||
    fail "$label has tracked or untracked changes; preserve them and resolve outside M0B"
}

preflight_checkout() {
  local repository=$1 expected=$2 label=$3 branch=${4:-} head branch_head
  checkout_must_be_clean "$repository" "$label"
  if head=$(git -C "$repository" rev-parse --verify HEAD 2>/dev/null); then
    [[ "$head" == "$expected" ]] ||
      fail "$label HEAD differs from its pin; refusing to switch it"
  fi
  if [[ -n "$branch" ]] &&
     branch_head=$(git -C "$repository" rev-parse --verify "refs/heads/$branch" 2>/dev/null); then
    [[ "$branch_head" == "$expected" ]] ||
      fail "$label branch $branch differs from its pin; refusing to move it"
  fi
}

prepare_checkout() {
  local repository=$1 expected=$2 label=$3 branch=${4:-}
  [[ -d "$repository" ]] || mkdir -p -- "$repository"
  if ! is_git_checkout "$repository"; then
    [[ -z "$(find "$repository" -mindepth 1 -maxdepth 1 -print -quit)" ]] ||
      fail "$label path is neither empty nor a Git checkout"
    git init -q "$repository"
  fi
  preflight_checkout "$repository" "$expected" "$label" "$branch"
}

local_ref_must_be_absent_or_equal() {
  local repository=$1 reference=$2 expected=$3 label=$4 actual
  if actual=$(git -C "$repository" rev-parse --verify "$reference" 2>/dev/null); then
    [[ "$actual" == "$expected" ]] ||
      fail "$label local $reference differs from its pin; refusing to replace it"
  fi
}

remote_ref_must_equal() {
  local url=$1 reference=$2 expected=$3 actual
  actual=$(git ls-remote "$url" "$reference" |
    awk -v reference="$reference" '$2 == reference { print $1 }')
  [[ "$actual" == "$expected" ]] ||
    fail "remote $reference does not equal its pinned object"
}

preflight_existing_submodules() {
  local repository=$1 state line expected path nested head
  state=$(git -C "$repository" submodule status --cached --recursive) ||
    fail 'Dusklight submodule state is unavailable'
  [[ -n "$state" ]] || return 0
  while IFS= read -r line; do
    expected=${line:1:40}
    path=${line:42}
    path=${path%% *}
    nested="$repository/$path"
    if is_git_checkout "$nested"; then
      checkout_must_be_clean "$nested" "Dusklight submodule $path" all
      head=$(git -C "$nested" rev-parse --verify HEAD 2>/dev/null) ||
        fail "Dusklight submodule $path has no HEAD"
      [[ "$head" == "$expected" ]] ||
        fail "Dusklight submodule $path HEAD differs from its pin"
    elif [[ -d "$nested" &&
            -n "$(find "$nested" -mindepth 1 -maxdepth 1 -print -quit)" ]]; then
      fail "Dusklight submodule $path is not an empty checkout"
    fi
  done <<<"$state"
}

sync_dusklight() {
  local repository=$1 head
  if is_git_checkout "$repository" &&
      head=$(git -C "$repository" rev-parse --verify HEAD 2>/dev/null); then
    if [[ "$head" == "$DUSKLIGHT_M3C_COMMIT" ]]; then
      preflight_checkout "$repository" "$DUSKLIGHT_M3C_COMMIT" Dusklight "$DUSKLIGHT_M3C_BRANCH"
      return
    fi
    if [[ "$head" == "$DUSKLIGHT_M3B_COMMIT" ]]; then
      preflight_checkout "$repository" "$DUSKLIGHT_M3B_COMMIT" Dusklight "$DUSKLIGHT_M3B_BRANCH"
      return
    fi
    if [[ "$head" == "$DUSKLIGHT_M3A_COMMIT" ]]; then
      preflight_checkout "$repository" "$DUSKLIGHT_M3A_COMMIT" Dusklight "$DUSKLIGHT_M3A_BRANCH"
      return
    fi
    if [[ "$head" == "$DUSKLIGHT_M1B_COMMIT" ]]; then
      preflight_checkout "$repository" "$DUSKLIGHT_M1B_COMMIT" Dusklight "$DUSKLIGHT_M1B_BRANCH"
      return
    fi
  fi
  prepare_checkout "$repository" "$DUSKLIGHT_COMMIT" Dusklight "$DUSKLIGHT_BRANCH"
  local_ref_must_be_absent_or_equal \
    "$repository" "refs/tags/$DUSKLIGHT_TAG" "$DUSKLIGHT_COMMIT" Dusklight
  set_remote "$repository" vendor "$DUSKLIGHT_URL" Dusklight
  set_remote "$repository" upstream "$DUSKLIGHT_UPSTREAM_URL" Dusklight
  remote_ref_must_equal "$DUSKLIGHT_URL" "refs/tags/$DUSKLIGHT_TAG" "$DUSKLIGHT_COMMIT"
  git -C "$repository" fetch -q vendor \
    "refs/tags/$DUSKLIGHT_TAG:refs/tags/$DUSKLIGHT_TAG"
  git -C "$repository" checkout -q -B "$DUSKLIGHT_BRANCH" "$DUSKLIGHT_COMMIT"
  preflight_existing_submodules "$repository"
  git -C "$repository" submodule sync --recursive
  git -C "$repository" submodule update --init --recursive
  [[ "$(git -C "$repository" rev-parse HEAD)" == "$DUSKLIGHT_COMMIT" ]] ||
    fail 'Dusklight checkout commit differs from its pin'
  checkout_must_be_clean "$repository" Dusklight
}

verify_dusklight_offline() {
  local repository=$1 head
  [[ -d "$repository" ]] || fail 'Dusklight checkout is absent'
  is_git_checkout "$repository" ||
    fail 'Dusklight path is not a Git checkout'
  head=$(git -C "$repository" rev-parse HEAD)
  if [[ "$head" == "$DUSKLIGHT_M3C_COMMIT" ]]; then
    preflight_checkout "$repository" "$DUSKLIGHT_M3C_COMMIT" Dusklight "$DUSKLIGHT_M3C_BRANCH"
  elif [[ "$head" == "$DUSKLIGHT_M3B_COMMIT" ]]; then
    preflight_checkout "$repository" "$DUSKLIGHT_M3B_COMMIT" Dusklight "$DUSKLIGHT_M3B_BRANCH"
  elif [[ "$head" == "$DUSKLIGHT_M3A_COMMIT" ]]; then
    preflight_checkout "$repository" "$DUSKLIGHT_M3A_COMMIT" Dusklight "$DUSKLIGHT_M3A_BRANCH"
  elif [[ "$head" == "$DUSKLIGHT_M1B_COMMIT" ]]; then
    preflight_checkout "$repository" "$DUSKLIGHT_M1B_COMMIT" Dusklight "$DUSKLIGHT_M1B_BRANCH"
  elif [[ "$head" == "$DUSKLIGHT_COMMIT" ]]; then
    preflight_checkout "$repository" "$DUSKLIGHT_COMMIT" Dusklight "$DUSKLIGHT_BRANCH"
  else
    fail 'Dusklight HEAD differs from its accepted pins'
  fi
}

sync_rcheevos() {
  local repository=$1
  prepare_checkout "$repository" "$RCHEEVOS_COMMIT" rcheevos
  local_ref_must_be_absent_or_equal \
    "$repository" "refs/tags/$RCHEEVOS_TAG" "$RCHEEVOS_TAG_OBJECT" rcheevos
  set_remote "$repository" origin "$RCHEEVOS_URL" rcheevos
  remote_ref_must_equal "$RCHEEVOS_URL" "refs/tags/$RCHEEVOS_TAG" "$RCHEEVOS_TAG_OBJECT"
  remote_ref_must_equal "$RCHEEVOS_URL" "refs/tags/$RCHEEVOS_TAG^{}" "$RCHEEVOS_COMMIT"
  git -C "$repository" fetch -q origin \
    "refs/tags/$RCHEEVOS_TAG:refs/tags/$RCHEEVOS_TAG"
  git -C "$repository" checkout -q --detach "$RCHEEVOS_COMMIT"
  [[ "$(git -C "$repository" rev-parse HEAD)" == "$RCHEEVOS_COMMIT" ]] ||
    fail 'rcheevos checkout commit differs from its pin'
  [[ "$(git -C "$repository" rev-parse "refs/tags/$RCHEEVOS_TAG")" == "$RCHEEVOS_TAG_OBJECT" ]] ||
    fail 'rcheevos tag object differs from its pin'
  checkout_must_be_clean "$repository" rcheevos
}

sync_nod() {
  local repository=$1
  prepare_checkout "$repository" "$NOD_COMMIT" NOD
  local_ref_must_be_absent_or_equal \
    "$repository" "refs/tags/$NOD_TAG" "$NOD_COMMIT" NOD
  set_remote "$repository" origin "$NOD_URL" NOD
  remote_ref_must_equal "$NOD_URL" "refs/tags/$NOD_TAG" "$NOD_COMMIT"
  git -C "$repository" fetch -q origin \
    "refs/tags/$NOD_TAG:refs/tags/$NOD_TAG"
  git -C "$repository" checkout -q --detach "$NOD_COMMIT"
  [[ "$(git -C "$repository" rev-parse HEAD)" == "$NOD_COMMIT" ]] ||
    fail 'NOD checkout commit differs from its pin'
  [[ "$(git -C "$repository" rev-parse "refs/tags/$NOD_TAG")" == "$NOD_COMMIT" ]] ||
    fail 'NOD tag differs from its pin'
  checkout_must_be_clean "$repository" NOD
}

fetch_nod_cargo() {
  local repository=$1
  require_command cargo
  cargo fetch --locked --manifest-path "$repository/nod-ffi/Cargo.toml"
}

verify_nod_offline() {
  local repository=$1
  [[ -d "$repository" ]] || fail 'NOD checkout is absent'
  is_git_checkout "$repository" ||
    fail 'NOD path is not a Git checkout'
  [[ "$(git -C "$repository" rev-parse HEAD)" == "$NOD_COMMIT" ]] ||
    fail 'NOD checkout commit differs from its pin'
  [[ "$(git -C "$repository" rev-parse "refs/tags/$NOD_TAG")" == "$NOD_COMMIT" ]] ||
    fail 'NOD tag differs from its pin'
  checkout_must_be_clean "$repository" NOD
}

record_submodules() {
  git -C "$1" submodule status --recursive |
    awk '
      substr($0, 1, 1) != " " { exit 1 }
      {
        sha = substr($0, 2, 40)
        path = substr($0, 43)
        sub(/[[:space:]].*$/, "", path)
        print "DUSKLIGHT_SUBMODULE_" path "=" sha
      }
    ' |
    LC_ALL=C sort
}

write_m3c_lock_fields() {
  printf 'DUSKLIGHT_M3C_COMMIT=%s\n' "$DUSKLIGHT_M3C_COMMIT"
  printf 'DUSKLIGHT_M3C_BRANCH=%s\n' "$DUSKLIGHT_M3C_BRANCH"
  printf 'M3C_PERSISTENT_STORAGE_SERVICE_ID=%s\n' "$M3C_PERSISTENT_STORAGE_SERVICE_ID"
  printf 'M3C_PERSISTENT_STORAGE_SERVICE_VERSION=%s\n' "$M3C_PERSISTENT_STORAGE_SERVICE_VERSION"
  printf 'M3C_PERSISTENT_STORAGE_PATH_MAX=%s\n' "$M3C_PERSISTENT_STORAGE_PATH_MAX"
  printf 'M3C_PERSISTENT_STORAGE_SEGMENT_MAX=%s\n' "$M3C_PERSISTENT_STORAGE_SEGMENT_MAX"
  printf 'M3C_PERSISTENT_STORAGE_FILE_MAX=%s\n' "$M3C_PERSISTENT_STORAGE_FILE_MAX"
  printf 'M3C_PERSISTENT_STORAGE_QUOTA_MAX=%s\n' "$M3C_PERSISTENT_STORAGE_QUOTA_MAX"
  printf 'M3C_PERSISTENT_STORAGE_QUOTA_FILES=%s\n' "$M3C_PERSISTENT_STORAGE_QUOTA_FILES"
  printf 'M3C_HOSTSERVICES_CTEST_CONFIGS=%s\n' "$M3C_HOSTSERVICES_CTEST_CONFIGS"
}

write_lock() {
  local root=$1 dusk=$2 rcheevos=$3 nod=$4 lock_temp
  preflight_lock "$root"
  lock_temp=$(mktemp "$root/.state/private/versions.lock.XXXXXX")
  {
    printf '%s\n' '# M0B reproducible source and toolchain lock'
    printf 'DUSKLIGHT_VENDOR_URL=%s\n' "$DUSKLIGHT_URL"
    printf '%s\n' 'DUSKLIGHT_VENDOR_REMOTE=vendor'
    printf 'DUSKLIGHT_UPSTREAM_URL=%s\n' "$DUSKLIGHT_UPSTREAM_URL"
    printf 'DUSKLIGHT_BASELINE_BRANCH=%s\n' "$DUSKLIGHT_BRANCH"
    printf 'DUSKLIGHT_TAG=%s\n' "$DUSKLIGHT_TAG"
    printf '%s\n' 'DUSKLIGHT_TAG_TYPE=lightweight'
    printf 'DUSKLIGHT_TAG_TARGET_COMMIT=%s\n' "$DUSKLIGHT_COMMIT"
    printf 'DUSKLIGHT_RELEASE_COMMIT=%s\n' "$DUSKLIGHT_COMMIT"
    write_m3c_lock_fields
    record_submodules "$dusk"
    printf 'RCHEEVOS_URL=%s\n' "$RCHEEVOS_URL"
    printf '%s\n' 'RCHEEVOS_REMOTE=origin'
    printf 'RCHEEVOS_TAG=%s\n' "$RCHEEVOS_TAG"
    printf 'RCHEEVOS_TAG_OBJECT=%s\n' "$RCHEEVOS_TAG_OBJECT"
    printf 'RCHEEVOS_PEELED_COMMIT=%s\n' "$RCHEEVOS_COMMIT"
    printf 'NOD_URL=%s\n' "$NOD_URL"
    printf '%s\n' 'NOD_REMOTE=origin'
    printf 'NOD_TAG=%s\n' "$NOD_TAG"
    printf '%s\n' 'NOD_TAG_TYPE=lightweight'
    printf 'NOD_COMMIT=%s\n' "$NOD_COMMIT"
    printf 'HOST_OS=%s\n' "$(uname -s)"
    printf 'HOST_CPU=%s\n' "$(uname -m)"
    printf 'GIT_VERSION=%s\n' "$(git --version | awk '{ print $3 }')"
    printf 'COMPILER_VERSION=%s\n' "$(clang --version | sed -n '1p')"
    printf 'CMAKE_VERSION=%s\n' "$("$DUSK_CMAKE" --version | awk 'NR == 1 { print $3 }')"
    printf 'PYTHON_VERSION=%s\n' "$(python3 --version | awk '{ print $2 }')"
    printf 'JDK_VERSION=%s\n' "$("$JAVA_HOME/bin/java" -version 2>&1 |
      sed -nE '1{s/.*version "([^"]+)".*/\1/p;}')"
    printf 'ANDROID_NDK_VERSION=%s\n' "$DUSK_REQUIRED_NDK_VERSION"
    printf 'ANDROID_NINJA_VERSION=%s\n' "$("$ANDROID_NINJA" --version)"
    printf 'ADB_VERSION=%s\n' "$("$ANDROID_ADB" version |
      awk '/^Android Debug Bridge version/ { print $NF; exit }')"
    printf 'DUSKLIGHT_CHECKOUT_COMMIT=%s\n' "$(git -C "$dusk" rev-parse HEAD)"
    printf 'DUSKLIGHT_CHECKOUT_BRANCH=%s\n' "$(git -C "$dusk" branch --show-current)"
    printf 'RCHEEVOS_CHECKOUT_COMMIT=%s\n' "$(git -C "$rcheevos" rev-parse HEAD)"
    printf 'NOD_CHECKOUT_COMMIT=%s\n' "$(git -C "$nod" rev-parse HEAD)"
  } >"$lock_temp"
  chmod 644 "$lock_temp"
  mv -f -- "$lock_temp" "$root/versions.lock"
}

preflight_lock() {
  local root=$1
  if git -C "$root" ls-files --error-unmatch -- versions.lock >/dev/null 2>&1; then
    git -C "$root" diff --quiet -- versions.lock ||
      fail 'versions.lock has tracked changes; refusing to replace it'
    git -C "$root" diff --cached --quiet -- versions.lock ||
      fail 'versions.lock has staged changes; refusing to replace it'
  elif [[ -e "$root/versions.lock" || -L "$root/versions.lock" ]]; then
    fail 'versions.lock is an untracked conflict; refusing to replace it'
  fi
}

report_adb_target() {
  local state model android_version abi
  if ! state=$("$ANDROID_ADB" get-state 2>/dev/null); then
    printf '%s\n' 'ADB: unavailable or unauthorized'
    return 0
  fi
  [[ "$state" == device ]] || {
    printf '%s\n' 'ADB: unavailable or unauthorized'
    return 0
  }
  model=$("$ANDROID_ADB" shell getprop ro.product.model 2>/dev/null)
  android_version=$("$ANDROID_ADB" shell getprop ro.build.version.release 2>/dev/null)
  abi=$("$ANDROID_ADB" shell getprop ro.product.cpu.abi 2>/dev/null)
  [[ "$model" == 'AYN Thor' && "$android_version" == 13 && "$abi" == arm64-v8a ]] ||
    fail 'authorized Android target does not match AYN Thor / Android 13 / arm64-v8a'
  printf '%s\n' 'ADB: AYN Thor, Android 13, arm64-v8a'
}

main() {
  set -Eeuo pipefail
  IFS=$'\n\t'
  umask 077

  local root ignored_path directory sdk_root candidate java_home sdkmanager_status offline=false
  if [[ "${1:-}" == '--offline' ]]; then
    offline=true
    shift
  fi
  [[ "$#" -eq 0 ]] || fail 'usage: bootstrap.sh [--offline]'
  root=$(root_from_goal) || fail 'cannot locate docs/90-GOAL-PROMPT.md'
  cd -- "$root"
  if [[ -e docs/ra.md || -L docs/ra.md ]]; then
    [[ -f docs/ra.md && ! -L docs/ra.md ]] ||
      fail 'docs/ra.md: present but not a regular file'
    chmod 600 docs/ra.md || fail 'docs/ra.md: present but mode could not be secured'
    printf '%s\n' 'docs/ra.md: present'
  else
    printf '%s\n' 'docs/ra.md: absent'
  fi
  require_command git
  require_command clang
  require_command cmake
  require_command python3

  # Validate M0A protections before creating or fetching any checkout.
  for ignored_path in \
    docs/ra.md \
    src/dusklight/.git \
    third_party/rcheevos/.git \
    third_party/nod/.git \
    .state/private/m0b-probe \
    example.iso \
    logs/private/m0b-probe \
    device-captures/private/m0b-probe; do
    must_ignore "$ignored_path"
  done

  for directory in \
    src/dusklight \
    src/ra-integration \
    third_party/rcheevos \
    third_party/nod \
    tools/rhash-cli \
    tools/ra-catalog \
    scripts \
    tests/unit \
    tests/fixtures \
    tests/device \
    artifacts/apk \
    artifacts/mods \
    artifacts/reports \
    logs/private \
    device-captures/private \
    .state/private; do
    mkdir -p -- "$directory"
  done
  chmod 700 logs/private device-captures/private .state/private

  if "$offline"; then
    verify_dusklight_offline "$root/src/dusklight"
    preflight_checkout "$root/third_party/rcheevos" "$RCHEEVOS_COMMIT" rcheevos
    verify_nod_offline "$root/third_party/nod"
  else
    sync_dusklight "$root/src/dusklight"
    sync_rcheevos "$root/third_party/rcheevos"
    sync_nod "$root/third_party/nod"
    fetch_nod_cargo "$root/third_party/nod"
  fi

  [[ -f "$root/src/dusklight/platforms/android/README.md" ]] ||
    fail 'Dusklight Android documentation is missing'
  if ! grep -Fq "ANDROID_NDK_VERSION=\"$DUSK_REQUIRED_NDK_VERSION\"" \
    "$root/src/dusklight/platforms/android/README.md"; then
    fail "Dusklight Android docs do not require NDK $DUSK_REQUIRED_NDK_VERSION"
  fi

  sdk_root=
  for candidate in \
    "${ANDROID_SDK_ROOT:-}" \
    "${ANDROID_HOME:-}" \
    "$HOME/Library/Android/sdk" \
    "$HOME/Android/Sdk" \
    "/opt/homebrew/share/android-commandlinetools"; do
    [[ -n "$candidate" && -x "$candidate/cmdline-tools/latest/bin/sdkmanager" ]] || continue
    sdk_root=$candidate
    break
  done
  [[ -n "$sdk_root" ]] || fail 'Android SDK with sdkmanager is required'
  if [[ ! -f "$sdk_root/ndk/$DUSK_REQUIRED_NDK_VERSION/source.properties" ]]; then
    java_home=${JAVA_HOME:-/opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home}
    [[ -x "$java_home/bin/java" ]] || fail 'JDK 17 or newer is required for sdkmanager'
    export JAVA_HOME=$java_home
    set +o pipefail
    /usr/bin/yes |
      "$sdk_root/cmdline-tools/latest/bin/sdkmanager" --sdk_root="$sdk_root" \
        --install "ndk;$DUSK_REQUIRED_NDK_VERSION"
    sdkmanager_status=${PIPESTATUS[1]}
    set -o pipefail
    [[ "$sdkmanager_status" -eq 0 ]] ||
      fail "sdkmanager could not install NDK $DUSK_REQUIRED_NDK_VERSION"
  fi

  # shellcheck source=env-android.sh
  source "$root/scripts/env-android.sh"
  [[ "$ANDROID_NDK_VERSION" == "$DUSK_REQUIRED_NDK_VERSION" ]] ||
    fail 'env-android selected an unexpected NDK version'
  write_lock "$root" "$root/src/dusklight" "$root/third_party/rcheevos" "$root/third_party/nod"
  "$root/scripts/check-no-secrets.sh" --tree --artifacts ||
    fail 'secret scan failed'
  report_adb_target
  printf '%s\n' 'bootstrap: complete'
}

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  main "$@"
fi
