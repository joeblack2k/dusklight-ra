M5C durable intent lifecycle evidence

M5C commits: 42604897612c2adb146ccad59f74d8e89f478ba3 (baseline review),
follow-up commit `ra-core: fix intent reconciliation bounds` (this report).
Scope: src/ra-integration/mods/ra_core/src/intent_store.hpp/.cpp,
src/ra-integration/tests/intent_store_test.cpp, docs/STATUS.md,
docs/29-DECISION-LOG.md.

Implemented: DUSKINT v1 state byte reuse with Queued=0, Confirmed=1 and
BlockedDefinitionChanged=2; queued-only append; creator-thread reconciliation;
atomic write-before-RAM publication; fail-closed input validation. M5C corrected
the unknown-state fixture to mutate record state byte 190, retained revision
corruption at byte 194, bounded remote unlocks and mappings independently at
4096, and added no-write coverage for malformed and oversize inputs.

Deferrals: no provider/public award ABI, runtime/shipping wiring, HTTP, award
transport, retry scheduler, catalog sync, UI, Android device, credentials,
ISO/media, or network validation.

Tests and evidence:
- Focused intent-store CTest: 1/1 passed in the existing default build.
- Exact-final Default/Debug/Release host build/CTest: 8/8 passed in each mode.
- ASan+UBSan focused intent-store CTest: 1/1 passed.
- TSan focused intent-store CTest: 1/1 passed.
- Existing Android ARM64 cache package build: passed; `ctest -N` reported 0 tests.
  No configure, dependency resolution, ADB, or device validation.
- `git diff --check`: passed. Staged/tree secret scans are run for this commit.

Security: no credentials, ISO/media contents, ADB/device access, or network
commands used. This report is private local evidence and contains no secrets.
Deferred runtime/provider/transport/UI/shipping and hardware/network gates remain
outside this milestone.
