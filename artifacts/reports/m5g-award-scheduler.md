# M5G standalone award scheduler

Accepted input: `d81f113`

M5G commits:
- `d15fc47cb17f1f620209d4bf97149a456c78679a` adds the bounded scheduler.
- `c7fd85d` blocks a session generation after protocol PermanentFailure.
- `7aa5dea` completes the transaction/outcome/thread test matrix and restores
  shipping isolation.
- `316b29e` skips future-dated intents without consuming their per-session
  attempt and continues to the first currently eligible Queued intent.

## Scope

M5G adds a creator-thread-owned `AwardScheduler` above the accepted M5E
protocol and M5F transport. The caller must provide an `IntentStore` already
loaded and reconciled for the exact fresh online Active session generation.
The scheduler does not query mappings or perform reconciliation itself.

It scans durable vector order and attempts each Queued achievement at most once
per scheduler generation. It borrows account bytes only while building the
fixed Game ID 3934/hash Casual request, allows one transport request in flight,
and copies callbacks into one mutex-protected completion slot. Only
creator-thread `pump()` may mutate the store.

`seconds_since_unlock` is derived only from durable `fact_time_unix_ms` and the
explicit caller timestamp: floor milliseconds to seconds, exact zero allowed,
future time fail-closed, and overflow clamped to `UINT32_MAX`.

Only Response+Awarded and Response+AlreadyAwarded call
`IntentStore::confirm_durable(id, sequence)`. That concrete API performs exactly
one transactionally persisted Queued-to-Confirmed transition without changing
the DUSKINT generation or schema. The implementation lives in a separate
archive object so RuntimeCore/shipping does not pull it in.

NotSent, transport ambiguity, Transient, and InvalidResponse remain durable
Queued and are not retried in the same generation; the next Queued intent may
proceed. PermanentFailure remains Queued but blocks the entire generation
because it may represent invalid credentials, game identity, or request
configuration. A confirmed server outcome followed by failed durable storage
also blocks the generation. A later fresh session must reconcile remote
unlocks before any retry.

There is no durable InFlight/Ambiguous state, attempt timestamp, retry timer,
backoff, RuntimeCore/provider/UI wiring, or shipping dependency.

## Primary verification

- Fresh Default build and full CTest: PASS, 11/11.
- Fresh Debug build and full CTest: PASS, 11/11.
- Fresh Release build and full CTest: PASS, 11/11.
- Release scheduler executable: PASS, 309 always-active checks under `NDEBUG`.
- Fresh ASan+UBSan focused IntentStore+scheduler CTest: PASS, 2/2.
- Fresh TSan focused IntentStore+scheduler CTest: PASS, 2/2.
- Android ARM64 existing offline cache built `ra_core_award_scheduler`,
  `ra_core_intent_store`, `ra-core`, and `ra-core_package`; `ctest -N`
  reports zero tests.
- `confirm_durable` tests cover argument/load/thread/state boundaries,
  exact ID+sequence, unchanged generation, atomic write failure, exact disk/RAM
  preservation, reload, and non-Queued rejection.
- Scheduler tests cover stable selection, Confirmed/Blocked skipping, one
  in-flight request, exact URL/method/headers/body/timeout/cap, Casual `h=0`,
  account bounds, synchronous refusal, zero handle, and all unlock-age edges.
- The complete HTTP/protocol matrix covers Awarded, AlreadyAwarded, NotSent,
  Timeout, Failed, ResponseTooLarge, Canceled, Transient, PermanentFailure,
  InvalidResponse, and Ambiguous behavior.
- Worker-thread callback posting does not mutate the store before creator
  `pump()`. Wrong generation/ID/no-in-flight/duplicate completions, durable
  confirm failure, wrong-thread API calls, invalidate, destruction, and late
  callbacks are fail-closed.
- A future-dated first intent does not starve a later eligible intent and
  remains eligible when its timestamp is reached in the same generation.
- CMake link inspection confirms `ra_core_award_scheduler` and the separate
  confirm object are absent from `ra-core`.
- Host and Android shipping libraries export exactly the five lifecycle
  symbols and contain no leaderboard-submit path.
- Host and Android shipping libraries are byte-identical to accepted M5E/M5F.
- `git diff --check`: PASS.
- `scripts/check-no-secrets.sh --staged`: PASS.
- Fresh task-only Luna Max review
  `019fe15d-6e71-7d53-adc8-9d08317b5710`: `VERDICT: SHIP`.

Host Release package SHA-256:
`280e0efa22eae5a320579312a27bee5d3246152fae936033a6066658802e198f`

Host Release shipping library SHA-256:
`004fd8d7201a976b219986cd4140461458a0fa87008c265b44be63592e18b497`

Host Release scheduler test SHA-256:
`11c6e2d115f8a3ae2bd6269f0a114c216d500014b533e43ac671ca17388c22ef`

Android package SHA-256:
`526b3529f7de18047e8fc6d3b0907e61bf65ea99481d082a51c96ddf07720021`

Android shipping library SHA-256:
`eb5abba9b0772c8fa53ec4ae54f21ea5ae736c441a82ff9f1bed7ef1e1eb2338`

## Boundaries

No network, credentials, ISO/media contents, ADB, device operation, runtime
wiring, provider execution, UI, retry loop, leaderboard submission, or live
award was used. Synthetic tests never contact RetroAchievements.

The user will perform gameplay navigation after the title screen. The later
manual acceptance must use normal gameplay and observe both server-confirmed
in-app behavior and the account-side Casual unlock. M5G does not satisfy that
gate.

All delegated M5G agents were fresh task-only agents whose rollout metadata was
verified as `gpt-5.6-luna` with `max` effort.

This report is ignored, untracked, present locally, and mode 0600.
