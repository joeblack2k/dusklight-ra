# M5G award scheduler

Status: implemented, bounded, host-only.

Scope is limited to `AwardScheduler`, the concrete `IntentStore::confirm_durable`
creator-thread API, focused test/CMake registration, and M5G documentation. The
scheduler assumes the store was loaded and reconciled for this exact fresh
Active session. It does not query mappings or reconcile.

The scheduler scans durable vector order, skips non-Queued and already attempted
achievement IDs, and allows one in-flight request. Requests use the existing
fixed game ID/hash and `h=0`; account views are borrowed only while building the
request. Unlock age is floor milliseconds to seconds, with future timestamps
rejected and overflow clamped. HTTP callbacks copy one completion under a mutex;
only creator-thread `pump()` touches the store or transport state.

`Awarded` and `AlreadyAwarded` call `confirm_durable(id, sequence)`. `NotSent`,
`Transient`, `InvalidResponse`, and `Ambiguous` remain durable Queued and are
not retried in the same generation. Protocol `PermanentFailure` is reported and
blocks the scheduler generation before returning; its durable state remains
Queued for recovery in a fresh session. A successful remote outcome with failed
durable confirmation also blocks the scheduler generation. Invalidation clears
completion, in-flight identity and attempted state and invalidates transport;
stale callbacks are ignored.

Evidence:

- Fresh Debug configure/build: `build/m5g-debug`, full CTest: 11/11 passed.
- Fresh Release focused configure/build: `build/m5g-release`; focused CTest
  `ra-core-award-scheduler`: 1/1 passed. The Release executable printed
  `award scheduler checks: 13`.
- No ASan, TSan, Android, ADB, network, credentials, or live gameplay check was run.

The scheduler test is always active and uses a local `HttpService` fake plus
`CatalogPersistentStorageFake`; this correction additionally verifies an actual
HTTP `PermanentFailure`, preservation of durable `Queued`, and fail-closed
same-generation blocking of the next intent. The broader M5G matrix, creator-
thread checks, and durable-confirm failure cases remain deferred and are not
claimed by this bounded correction.
