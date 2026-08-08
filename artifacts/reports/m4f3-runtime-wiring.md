# M4F3 runtime wiring report

SELF_REF: m4f3-runtime-wiring

Parent: `a9b84f6e68d2cf2c66e73e983642ed14bdf65225`

Integrated Dusklight commit: `c2d45a57eb8e0cda03f0c0a9cce44df67622b42f`
Integrated Dusklight tree: `60444ae4810273b01f6cb324c3bd3d091148927b`
Byte-identical build clone: `da2bc8a7e54d251d77162e1d4886c37af3a83fcd`

Nested Dusklight parent: `beb29748145a1e2cb1f6ef32edcc0e006d4babc0`

rcheevos: `2ad0b8672f68a48148620164510b963039e49eb1`

Aurora: `7e72d1bd1265e64752c67da11cdd10804880b274`

Android solib SHA-256: `4e15a5f2405d0862e60dff0c2cf192954c70743be7631e167c6fd4c2df525ac5`

Game: ID `3934`; hash `0d02d0c796d09d6df9109ffba0dca877`; GameCube `GZ2E01`.

Imports: exact `HostService@2`, `DiscService@1`, `HttpService@1` required minor 1,
`PersistentStorageService@1`, `SecretStorageService@1`.

Exports: `RaAwardService@1.1`; lifecycle `mod_ctx`, `mod_get_manifest`, `mod_initialize`,
`mod_update`, `mod_shutdown`.

Evidence:

```text
cmake -S src/ra-integration -B /tmp/dusk-m4f3-root-build -DDUSK_DIR=/tmp/dusk-m4f3-vendor.VVlhiI/dusklight -DRCHEEVOS_ROOT=/tmp/dusk-m4f3-vendor.VVlhiI/rcheevos -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build /tmp/dusk-m4f3-root-build --parallel 2
ctest --test-dir /tmp/dusk-m4f3-root-build --output-on-failure
```

Configure/build succeeded; fresh Default CTest passed `7/7`, Debug CTest passed `7/7`, Release
CTest passed `7/7`. The focused catalog harness passed normal `1/1`, ASan+UBSan `1/1`, and
TSan `1/1`; the focused ASan+UBSan runtime/session/catalog-transport set passed `3/3`, and
the TSan runtime/session/catalog-transport set passed `3/3` after the test waited for the
hash worker before mutating fake-disc state.
The complete nested hostservices suite with Aurora clone `7e72...` passed `10/10`; the focused
HTTP test passed as part of that suite. Current integrated Host Release artifacts:
packaged member/binary SHA-256
`06a31c009529b4c43caccd6021f3fe15dc68de0f9acd260a1c6695876e96cca4`; package SHA-256
`889c34d69a0758b88bbc60979ba5cd6fc598945b59cbfaf25f732e70ece0d359`.

No network, DNS, sockets, ADB, device, real credentials, ISO contents, or `docs/ra.md`
contents were used. `versions.lock` and `scripts/bootstrap.sh` were not changed. Remaining
Android ARM64 Release configure/build succeeded with local NDK 29.0.14206865 and Ninja, using
`BUILD_TESTING=OFF`; `ctest -N` reported `Total Tests: 0`.

```text
Android final packaged member/binary SHA-256:
87d7519900abd1c196252cc5ed63d97249c2913c4726465b797eecef5edb633e
Android final package SHA-256:
514aee9e8fa1873c8288ef0bb1f9b4d52d29703df807a6e224e6875d3be77fb3
```

Both current integrated packages contain duplicate platform-binary members; primary extraction
verified each duplicate pair byte-identical. Earlier member/package values in this report came
from temporary-path builds and are superseded by the current integrated artifacts above.
Dynamic exports are exactly the five lifecycle symbols. The compiled manifest contains the five
expected service IDs and `dev.dusklight.ra.award`; no test or fake symbols were present.

No network, DNS, sockets, ADB, device, real credentials, ISO contents, or `docs/ra.md`
contents were used. `versions.lock` and `scripts/bootstrap.sh` were not changed.

The focused catalog target now covers exact request metadata, fresh Active, separate-cache
fallbacks for unavailable/timeout, table-driven fail-closed result and response-shape cases,
wrong-handle and late-callback identity, invalidate/destruction and callback race, start-begin
failure, and reusable transport invalidation across a new generation. Registry-token exhaustion
and allocation OOM remain explicitly unforced residuals. This report uses `SELF_REF`, not a
literal root self-commit hash.
