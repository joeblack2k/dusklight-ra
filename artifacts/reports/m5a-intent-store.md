M5A durable generic intent store final correction

Scope: final bounded correction of the standalone ra-core IntentStore over
PersistentStorageService@1. Existing M5A commit amended in place; no second commit.
Original root: 2139babbd2061a93c2bdf4142587a80fb4bf1ab9

Production corrections:
- canonical portable path includes account digest, decimal game ID and lowercase game hash:
  `intents/<64hex-account>/<game-id>-<32hex-game-hash>.v1`
- null context, service-size, major/minor and function-pointer validation
- old RAM snapshot wiping before successful load replacement
- no-throw wiping of candidate intents after write and encoded bytes on all exits
- oversized mapping revision maps to TooLarge; invalid/empty revision maps to InvalidArgument

Test coverage:
- same-account/different-game path isolation with separate writes and exact reloads
- pre-load, NotFound-ready, identity/path, reload and deterministic bytes
- write-before-commit and exact write-failure preservation for all five write errors
- distinct achievement/fingerprint duplicates
- null context, service ABI/function boundaries, higher minor acceptance and wrong context
- invalid identity and intents, colon revision, multibyte evidence and malformed UTF-8
- 256 accepted intents and 257 rejected
- checksum-recomputed semantic corruption for header fields, generation, count, reserved
  fields, record state/reserved, lengths, contents and persisted duplicates
- truncation, trailing bytes, checksum corruption, free/wipe and RAM preservation
- creator-thread and shutdown behavior

Verification:
- focused normal test: `ctest --test-dir /tmp/dusk-m5a2 -R ra-core-intent-store`: 1/1 passed
- full one-configuration host build/CTest: 8/8 passed
- focused ASan+UBSan: 1/1 passed with macOS leak detection disabled because the runtime
  reports detect_leaks unsupported
- focused TSan: 1/1 passed
- final path-isolation correction focused normal: 1/1 passed
- final path-isolation correction full one-configuration host CTest: 8/8 passed
- final path-isolation correction focused ASan+UBSan: 1/1 passed
- final path-isolation correction focused TSan: 1/1 passed
- primary fresh Default, Debug and Release builds, followed by final path-change rebuilds:
  each full CTest 8/8 passed on the final source
- primary fresh ASan+UBSan with `detect_leaks=0`: focused intent-store test 1/1 passed
- primary fresh TSan: focused intent-store test 1/1 passed
- primary fresh Android ARM64 Release with `BUILD_TESTING=OFF`: standalone
  `ra_core_intent_store` built and `ctest -N` reported 0 tests
- Android ARM64 `libra_core_intent_store.a` SHA-256:
  `682aa9ab854b9a817bc5db3be8f974030f353cbeffb5fa7544d7c8978d09f5dd`
- Release shipping `ra-core.dylib` remained byte-identical to accepted M4F3:
  `06a31c009529b4c43caccd6021f3fe15dc68de0f9acd260a1c6695876e96cca4`
- final focused test additionally covers independent deterministic serialization,
  account/count corruption and an exact persisted duplicate-achievement record
- `git diff --check`: passed
- tree and artifact secret scans: passed

Not performed: network, credentials, media/ISO, docs/ra.md, device/ADB, provider, public
award ABI, HTTP, scheduler/retry/reconciliation, live catalog or shipping runtime linkage.
Runtime wrong-length game-hash coverage is not claimed because the public identity field is
compile-time fixed at 32 bytes.
