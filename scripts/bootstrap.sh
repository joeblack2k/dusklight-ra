#!/usr/bin/env bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077

DUSKLIGHT_URL=https://github.com/igawa6/dusklight.git
DUSKLIGHT_UPSTREAM_URL=https://github.com/TwilitRealm/dusklight.git
DUSKLIGHT_TAG=v1.4.1-ds-2.6
DUSKLIGHT_COMMIT=0e181e7f201cdad2430b4c9a974984ee95d3078f
DUSKLIGHT_BRANCH=baseline/v1.4.1-ds-2.6
RCHEEVOS_URL=https://github.com/RetroAchievements/rcheevos.git
RCHEEVOS_TAG=v12.4.0
RCHEEVOS_TAG_OBJECT=7572a3b86e7dac4b2f053f4a21b7793af093e97b
RCHEEVOS_COMMIT=2ad0b8672f68a48148620164510b963039e49eb1
ANDROID_NDK_VERSION=29.0.14206865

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

must_ignore() {
  git check-ignore -q --no-index -- "$1" ||
    fail "M0A ignore missing for $1"
}

set_remote() {
  local repository=$1 name=$2 url=$3 actual
  actual=$(git -C "$repository" remote get-url "$name" 2>/dev/null || true)
  if [[ -z "$actual" ]]; then
    git -C "$repository" remote add "$name" "$url"
  elif [[ "$actual" != "$url" ]]; then
    fail "$repository remote $name does not match its pinned URL"
  fi
}

init_checkout() {
  local repository=$1
  [[ -d "$repository" ]] || mkdir -p -- "$repository"
  if [[ ! -d "$repository/.git" ]]; then
    [[ -z "$(find "$repository" -mindepth 1 -maxdepth 1 -print -quit)" ]] ||
      fail "$repository is not an empty Git checkout"
    git init -q "$repository"
  fi
}

remote_ref_must_equal() {
  local url=$1 reference=$2 expected=$3 actual
  actual=$(git ls-remote "$url" "$reference" |
    awk -v reference="$reference" '$2 == reference { print $1 }')
  [[ "$actual" == "$expected" ]] ||
    fail "remote $reference does not equal its pinned object"
}

checkout_must_be_clean() {
  [[ -z "$(git -C "$1" status --porcelain)" ]] ||
    fail "$1 has local changes; preserve them and resolve outside M0B"
}

sync_dusklight() {
  local repository=$1
  init_checkout "$repository"
  set_remote "$repository" vendor "$DUSKLIGHT_URL"
  set_remote "$repository" upstream "$DUSKLIGHT_UPSTREAM_URL"
  remote_ref_must_equal "$DUSKLIGHT_URL" "refs/tags/$DUSKLIGHT_TAG" "$DUSKLIGHT_COMMIT"
  git -C "$repository" fetch -q --force vendor \
    "refs/tags/$DUSKLIGHT_TAG:refs/tags/$DUSKLIGHT_TAG"
  git -C "$repository" checkout -q -B "$DUSKLIGHT_BRANCH" "$DUSKLIGHT_COMMIT"
  git -C "$repository" submodule sync --recursive
  git -C "$repository" submodule update --init --recursive
  [[ "$(git -C "$repository" rev-parse HEAD)" == "$DUSKLIGHT_COMMIT" ]] ||
    fail 'Dusklight checkout commit differs from its pin'
  checkout_must_be_clean "$repository"
}

sync_rcheevos() {
  local repository=$1
  init_checkout "$repository"
  set_remote "$repository" origin "$RCHEEVOS_URL"
  remote_ref_must_equal "$RCHEEVOS_URL" "refs/tags/$RCHEEVOS_TAG" "$RCHEEVOS_TAG_OBJECT"
  remote_ref_must_equal "$RCHEEVOS_URL" "refs/tags/$RCHEEVOS_TAG^{}" "$RCHEEVOS_COMMIT"
  git -C "$repository" fetch -q --force origin \
    "refs/tags/$RCHEEVOS_TAG:refs/tags/$RCHEEVOS_TAG"
  git -C "$repository" checkout -q --detach "$RCHEEVOS_COMMIT"
  [[ "$(git -C "$repository" rev-parse HEAD)" == "$RCHEEVOS_COMMIT" ]] ||
    fail 'rcheevos checkout commit differs from its pin'
  [[ "$(git -C "$repository" rev-parse "refs/tags/$RCHEEVOS_TAG")" == "$RCHEEVOS_TAG_OBJECT" ]] ||
    fail 'rcheevos tag object differs from its pin'
  checkout_must_be_clean "$repository"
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

write_lock() {
  local root=$1 dusk=$2 rcheevos=$3 lock_temp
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
    record_submodules "$dusk"
    printf 'RCHEEVOS_URL=%s\n' "$RCHEEVOS_URL"
    printf '%s\n' 'RCHEEVOS_REMOTE=origin'
    printf 'RCHEEVOS_TAG=%s\n' "$RCHEEVOS_TAG"
    printf 'RCHEEVOS_TAG_OBJECT=%s\n' "$RCHEEVOS_TAG_OBJECT"
    printf 'RCHEEVOS_PEELED_COMMIT=%s\n' "$RCHEEVOS_COMMIT"
    printf 'HOST_OS=%s\n' "$(uname -s)"
    printf 'HOST_CPU=%s\n' "$(uname -m)"
    printf 'GIT_VERSION=%s\n' "$(git --version | awk '{ print $3 }')"
    printf 'COMPILER_VERSION=%s\n' "$(clang --version | sed -n '1p')"
    printf 'CMAKE_VERSION=%s\n' "$("$DUSK_CMAKE" --version | awk 'NR == 1 { print $3 }')"
    printf 'PYTHON_VERSION=%s\n' "$(python3 --version | awk '{ print $2 }')"
    printf 'JDK_VERSION=%s\n' "$("$JAVA_HOME/bin/java" -version 2>&1 |
      sed -nE '1{s/.*version "([^"]+)".*/\1/p;}')"
    printf 'ANDROID_NDK_VERSION=%s\n' "$ANDROID_NDK_VERSION"
    printf 'ANDROID_NINJA_VERSION=%s\n' "$("$ANDROID_NINJA" --version)"
    printf 'ADB_VERSION=%s\n' "$("$ANDROID_ADB" version |
      awk '/^Android Debug Bridge version/ { print $NF; exit }')"
    printf 'DUSKLIGHT_CHECKOUT_COMMIT=%s\n' "$(git -C "$dusk" rev-parse HEAD)"
    printf 'RCHEEVOS_CHECKOUT_COMMIT=%s\n' "$(git -C "$rcheevos" rev-parse HEAD)"
  } >"$lock_temp"
  chmod 644 "$lock_temp"
  mv -f -- "$lock_temp" "$root/versions.lock"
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

root=$(root_from_goal) || fail 'cannot locate docs/90-GOAL-PROMPT.md'
cd -- "$root"
require_command git
require_command clang
require_command cmake
require_command python3

# Validate M0A protections before creating or fetching any checkout.
for ignored_path in \
  docs/ra.md \
  src/dusklight/.git \
  third_party/rcheevos/.git \
  .state/private/m0b-probe \
  example.iso \
  logs/private/m0b-probe \
  device-captures/private/m0b-probe; do
  must_ignore "$ignored_path"
done
if [[ -e docs/ra.md ]]; then
  printf '%s\n' 'docs/ra.md: present (not read)'
else
  printf '%s\n' 'docs/ra.md: absent'
fi

for directory in \
  src/dusklight \
  src/ra-integration \
  third_party/rcheevos \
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

sync_dusklight "$root/src/dusklight"
sync_rcheevos "$root/third_party/rcheevos"

[[ -f "$root/src/dusklight/platforms/android/README.md" ]] ||
  fail 'Dusklight Android documentation is missing'
if ! grep -Fq "ANDROID_NDK_VERSION=\"$ANDROID_NDK_VERSION\"" \
  "$root/src/dusklight/platforms/android/README.md"; then
  fail "Dusklight Android docs do not require NDK $ANDROID_NDK_VERSION"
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
if [[ ! -f "$sdk_root/ndk/$ANDROID_NDK_VERSION/source.properties" ]]; then
  java_home=${JAVA_HOME:-/opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home}
  [[ -x "$java_home/bin/java" ]] || fail 'JDK 17 or newer is required for sdkmanager'
  export JAVA_HOME=$java_home
  set +o pipefail
  /usr/bin/yes |
    "$sdk_root/cmdline-tools/latest/bin/sdkmanager" --sdk_root="$sdk_root" \
      --install "ndk;$ANDROID_NDK_VERSION"
  sdkmanager_status=${PIPESTATUS[1]}
  set -o pipefail
  [[ "$sdkmanager_status" -eq 0 ]] ||
    fail "sdkmanager could not install NDK $ANDROID_NDK_VERSION"
fi

# shellcheck source=env-android.sh
source "$root/scripts/env-android.sh"
write_lock "$root" "$root/src/dusklight" "$root/third_party/rcheevos"
report_adb_target
printf '%s\n' 'bootstrap: complete'
