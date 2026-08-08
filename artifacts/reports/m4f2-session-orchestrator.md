# M4F2 Session Orchestrator Evidence

- Parent commit: `46567bc8345d93a8204063dc6ee4b11d79bcbb37`
- Reviewed revision: this commit (`ra-core: add offline session orchestration`); resolve its object ID with `git rev-parse HEAD`.
- Scope: standalone offline SessionOrchestrator and network-first catalog fallback policy only.
- Shipping boundary: `ra-core.dusk` source linkage unchanged; no real HTTP execution, runtime wiring,
  provider ABI, credentials, ADB, or network action.

## Verification

- Host commands:

  ```sh
  cmake -S src/ra-integration -B /tmp/dusk-m4f2-host-default -DBUILD_TESTING=ON
  cmake --build /tmp/dusk-m4f2-host-default -j4
  ctest --test-dir /tmp/dusk-m4f2-host-default --output-on-failure
  cmake -S src/ra-integration -B /tmp/dusk-m4f2-host-debug -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug
  cmake --build /tmp/dusk-m4f2-host-debug -j4
  ctest --test-dir /tmp/dusk-m4f2-host-debug --output-on-failure
  cmake -S src/ra-integration -B /tmp/dusk-m4f2-host-release -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
  cmake --build /tmp/dusk-m4f2-host-release -j4
  ctest --test-dir /tmp/dusk-m4f2-host-release --output-on-failure
  ```

- Fresh host Default, Debug, and Release each passed `6/6`.
- Fallback snapshots for both Timeout and Unavailable assert exactly one Matched mapping status.
- ASan+UBSan: standalone orchestrator test passed. The initial macOS run with
  `ASAN_OPTIONS=detect_leaks=1` was rejected because that runtime does not support leak detection;
  the same instrumented binary then passed with `halt_on_error=1`.
- TSan: standalone orchestrator test passed with `halt_on_error=1`.
- Sanitizer commands:

  ```sh
  cmake -S src/ra-integration -B /tmp/dusk-m4f2-asan -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer' -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer' -DCMAKE_EXE_LINKER_FLAGS='-fsanitize=address,undefined' -DCMAKE_SHARED_LINKER_FLAGS='-fsanitize=address,undefined'
  ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir /tmp/dusk-m4f2-asan -R ra-core-session-orchestrator --output-on-failure
  cmake -S src/ra-integration -B /tmp/dusk-m4f2-tsan -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_FLAGS='-fsanitize=thread -fno-omit-frame-pointer' -DCMAKE_CXX_FLAGS='-fsanitize=thread -fno-omit-frame-pointer' -DCMAKE_EXE_LINKER_FLAGS='-fsanitize=thread' -DCMAKE_SHARED_LINKER_FLAGS='-fsanitize=thread'
  TSAN_OPTIONS=halt_on_error=1 ctest --test-dir /tmp/dusk-m4f2-tsan -R ra-core-session-orchestrator --output-on-failure
  ```

- Android command:

  ```sh
  source scripts/env-android.sh
  "$DUSK_CMAKE" -S src/ra-integration -B /tmp/dusk-m4f2-android-arm64 -G Ninja -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 -DDUSK_DIR="$PWD/src/dusklight" -DDUSK_GAME_SOLIB="$PWD/src/dusklight/build/android-arm64/libmain.so" -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
  "$DUSK_CMAKE" --build /tmp/dusk-m4f2-android-arm64 --target ra_core_session_orchestrator ra-core_package -j4
  ctest --test-dir /tmp/dusk-m4f2-android-arm64 -N
  ```

- Fresh Android ARM64 Release built `ra_core_session_orchestrator` and `ra-core_package`;
  `ctest -N` reported `0` tests.
- Shipping hashes: host
  `26fc1dfa265285d6b8d9f7b3020f77bfc53c278abb46393e29a011a8f0c5e672`;
  Android
  `b0a22f035f5988fb6a2930e2456f2ec139a681707fe9b8984671f90ceb0e45f4`;
  `mod.json`
  `e8e338ce86eab857cc0506e501ff0415f851945b8e496105a589ffe9c3378138`.
- Both duplicate platform-library entries in each package compared byte-identically.
- Manifest check found only `dev.twilitrealm.dusklight.host@2:0` and
  `dev.twilitrealm.dusklight.disc@1:0`; host and Android each exported exactly five lifecycle
  symbols. Focused shipping marker scans found no catalog protocol or orchestrator marker.
- `check-no-secrets.sh --staged --tree --artifacts`, diff whitespace, write-scope, prohibited
  shipping-path, and standalone network-surface checks all passed.

## Judgment

Persisted catalog data is never considered fresh. Only the active generation's first valid 2xx
catalog response may start a session. A fully matched cache is an offline-only fallback for
Unavailable or Timeout; it starts no session and leaves awards inactive. Ambiguous server results,
cancel, malformed completion, parser, gate, and store failures block without deleting cache.

## Residual

M4F3 remains open for real transport callback lifetime, runtime/shipping linkage, imports, and all
real network execution.
