# Dusklight RetroAchievements addon

This repository contains the game-specific RetroAchievements addon for Dusklight:

- `ra-core.dusk` provides the Casual-only RetroAchievements session and transport;
- `tp-gz2e01-ra.dusk` provides the semantic achievement provider for GameCube USA `GZ2E01` (RA game `3934`).

The source is public so the addon can be inspected and rebuilt. The repository does not contain an ISO, saves,
credentials, or Nintendo assets.

## Build locally

Requirements: CMake 3.25+, Ninja, a C++ toolchain, Python 3, the Dusklight source tree, and rcheevos `v12.4.0`.
The build uses the Dusklight Mod SDK and produces native packages for the selected host platform.

```sh
git clone https://github.com/joeblack2k/dusklight-ra.git
git clone --recurse-submodules https://github.com/TwilitRealm/dusklight.git /tmp/dusklight
git clone --branch v12.4.0 --depth 1 https://github.com/RetroAchievements/rcheevos.git /tmp/rcheevos
cd dusklight-ra

python3 scripts/build-mods.py \
  --dusk-dir /tmp/dusklight \
  --rcheevos-dir /tmp/rcheevos \
  --build-dir build/mods \
  --output-dir artifacts/mods \
  --platform linux-x86_64 \
  --version local
```

Use `macos-arm64` on Apple Silicon, `windows-amd64` on Windows x64, and `android-aarch64` for Android ARM64.

The two output files are copied to `artifacts/mods/`. Put both `.dusk` files in Dusklight's user `mods` directory and
restart Dusklight. Platform libraries are intentionally native; a macOS package cannot be used on Windows or Linux.

For Android ARM64, add these CMake arguments to the same command:

```text
--cmake-arg=-DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake
--cmake-arg=-DANDROID_ABI=arm64-v8a
--cmake-arg=-DANDROID_PLATFORM=android-26
```

## Releases

Pushing a tag matching `v*` starts the public GitHub Actions release workflow. It builds and publishes both addon
packages for Android ARM64, macOS ARM64, Windows x64, and Linux x64, together with `SHA256SUMS` and a build manifest.
The downloadable assets are on the [Releases page](https://github.com/joeblack2k/dusklight-ra/releases).

The workflow pins the Dusklight source and rcheevos revision. Update those pins deliberately when the host ABI changes.
Online RA operation still requires a Dusklight build that exposes the matching host services; the addon remains
source-compatible with older SDK layouts through its compatibility headers.

## Credentials

Create a local ignored `docs/ra.md` only when a local catalog or login tool needs it. Never commit that file or put a
RetroAchievements key in an issue, build log, release asset, or GitHub Actions variable.
