#!/usr/bin/env bash
# Source this file before configuring an Android Dusklight preset.
case "${ZSH_EVAL_CONTEXT:-}" in
  *:file) ;;
  *)
    case "$0" in
      *env-android.sh)
        printf '%s\n' 'source scripts/env-android.sh; do not execute it' >&2
        exit 2
        ;;
    esac
    ;;
esac

env_android_fail() {
  printf 'env-android: %s\n' "$1" >&2
  return 1
}

env_android_cmake_is_valid() {
  local candidate=$1 version major minor
  [[ -x "$candidate" ]] || return 1
  version=$("$candidate" --version 2>/dev/null | awk 'NR == 1 { print $3; exit }')
  IFS=. read -r major minor _ <<<"$version"
  [[ "$major" =~ ^[0-9]+$ && "$minor" =~ ^[0-9]+$ ]] &&
    ((major > 3 || (major == 3 && minor >= 25)))
}

env_android_root=$(pwd -P) || return 1
while [[ "$env_android_root" != / &&
         ! -f "$env_android_root/docs/90-GOAL-PROMPT.md" ]]; do
  env_android_root=${env_android_root%/*}
done
[[ -f "$env_android_root/docs/90-GOAL-PROMPT.md" ]] ||
  { env_android_fail 'project root not found'; return 1; }

ANDROID_NDK_VERSION=29.0.14206865
export ANDROID_NDK_VERSION

env_android_sdk=
for env_android_candidate in \
  "${ANDROID_SDK_ROOT:-}" \
  "${ANDROID_HOME:-}" \
  "$HOME/Library/Android/sdk" \
  "$HOME/Android/Sdk" \
  "/opt/homebrew/share/android-commandlinetools"; do
  [[ -n "$env_android_candidate" ]] || continue
  if [[ -x "$env_android_candidate/cmdline-tools/latest/bin/sdkmanager" ]]; then
    env_android_sdk=$env_android_candidate
    break
  fi
done
[[ -n "$env_android_sdk" ]] ||
  { env_android_fail 'Android SDK with sdkmanager is required'; return 1; }

env_android_ndk="$env_android_sdk/ndk/$ANDROID_NDK_VERSION"
[[ -f "$env_android_ndk/source.properties" ]] ||
  { env_android_fail "required NDK $ANDROID_NDK_VERSION is not installed"; return 1; }
env_android_adb="$env_android_sdk/platform-tools/adb"
[[ -x "$env_android_adb" ]] ||
  { env_android_fail 'Android SDK platform-tools/adb is required'; return 1; }
env_android_ninja=$(
  find "$env_android_sdk/cmake" -type f -path '*/bin/ninja' -perm -111 -print 2>/dev/null |
    LC_ALL=C sort |
    tail -n 1
)
[[ -n "$env_android_ninja" ]] ||
  { env_android_fail 'Android SDK bundled Ninja is required'; return 1; }

env_android_java=
for env_android_candidate in \
  "${JAVA_HOME:-}" \
  "/opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home"; do
  [[ -n "$env_android_candidate" && -x "$env_android_candidate/bin/java" ]] || continue
  env_android_java=$env_android_candidate
  break
done
[[ -n "$env_android_java" ]] ||
  { env_android_fail 'JDK 17 or newer is required'; return 1; }
env_android_java_major=$(
  "$env_android_java/bin/java" -version 2>&1 |
    sed -nE '1{s/.*version "([0-9]+).*/\1/p;}'
)
[[ "$env_android_java_major" =~ ^[0-9]+$ && "$env_android_java_major" -ge 17 ]] ||
  { env_android_fail 'JDK 17 or newer is required'; return 1; }

env_android_cmake=${DUSK_CMAKE:-}
if ! env_android_cmake_is_valid "$env_android_cmake"; then
  env_android_cmake=$(command -v cmake || true)
fi
[[ -n "$env_android_cmake" ]] ||
  { env_android_fail 'CMake 3.25 or newer is required'; return 1; }
env_android_cmake_version=$(
  "$env_android_cmake" --version 2>/dev/null |
    awk 'NR == 1 { print $3; exit }'
)
IFS=. read -r env_android_cmake_major env_android_cmake_minor _ <<<"$env_android_cmake_version"
[[ "$env_android_cmake_major" =~ ^[0-9]+$ &&
   "$env_android_cmake_minor" =~ ^[0-9]+$ ]] ||
  { env_android_fail 'cannot determine CMake version'; return 1; }
((env_android_cmake_major > 3 ||
  (env_android_cmake_major == 3 && env_android_cmake_minor >= 25))) ||
  { env_android_fail 'CMake 3.25 or newer is required'; return 1; }

export ANDROID_SDK_ROOT=$env_android_sdk
export ANDROID_HOME=$env_android_sdk
export ANDROID_NDK_ROOT=$env_android_ndk
export JAVA_HOME=$env_android_java
export ANDROID_SDKMANAGER="$env_android_sdk/cmdline-tools/latest/bin/sdkmanager"
export ANDROID_ADB=$env_android_adb
export ANDROID_NINJA=$env_android_ninja
export DUSK_CMAKE=$env_android_cmake
export PATH="$(dirname -- "$ANDROID_ADB"):$(dirname -- "$ANDROID_NINJA"):$JAVA_HOME/bin:$PATH"
