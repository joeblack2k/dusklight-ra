# M5H RuntimeCore award integration

Implementation commit: `26235ea`

## Scope

M5H links the accepted M5E protocol, M5F transport, and M5G scheduler into the
shipping `ra-core` runtime. A scheduler is created only after a Fresh online
`Active` session has loaded and reconciled the exact account, game ID 3934,
approved game hash, session generation, remote unlocks, and live-ready matched
mapping revisions.

The existing creator-thread `RuntimeCore::update()` pumps completions and asks
the scheduler for the next durable Queued intent. It uses the platform wall
clock only to derive `seconds_since_unlock`; no clock service, timer, retry
loop, backoff, UI, provider ABI, durable schema, or leaderboard-submit path was
added. Requests remain Casual-only (`h=0`) and one-at-a-time.

`Awarded` and `AlreadyAwarded` are confirmed through the accepted transactional
IntentStore path. Timeout and ambiguous outcomes remain Queued and are not
retried by that scheduler generation. A permanent protocol failure or durable
confirmation failure destroys the current award scheduler, keeps the gameplay
session Active, and leaves durable Queued state for reconciliation and retry in
a later fresh session.

The scheduler is invalidated and destroyed before its referenced IntentStore
on disc, provider, session, lifecycle, replacement, and shutdown boundaries.
Late callbacks retain no path to mutate a destroyed store.

## Primary verification

- Fresh Default build/package and full CTest: PASS, 11/11.
- Fresh Debug build/package and full CTest: PASS, 11/11.
- Fresh Release build/package and full CTest: PASS, 11/11.
- Fresh ASan+UBSan focused RuntimeCore+IntentStore+scheduler CTest: PASS, 3/3.
- Fresh TSan focused RuntimeCore+IntentStore+scheduler CTest: PASS, 3/3.
- Fresh Android ARM64 Release build/package: PASS; `ctest -N` reports zero
  Android tests.
- Runtime fake test covers no send in OfflineActive, exact Casual award request,
  one in-flight request, timeout without same-generation retry, provider
  invalidation/cancel, ignored late callback, fresh-generation retry, durable
  Awarded confirmation, and permanent failure stopping only award scheduling.
- Host and Android libraries export exactly the five mod lifecycle symbols.
- Host and Android libraries contain no
  `rc_api_*_submit_lboard_entry*` implementation.
- Synthetic runtime requests use only the local `FakeHttp`; no live endpoint is
  contacted.
- Fresh task-only Luna Max review
  `019fe16f-e1e9-7ac3-9423-71edb7febc5e`: `VERDICT: SHIP`.

Host Release package SHA-256:
`cd723ab2887f69479703cbf194a3183e077c92e58c4ad22f805b284e7654bc99`

Host Release shipping library SHA-256:
`3d03e923e1450502b8796e93adeadc0f85b612a10cde268d3c5953ce5040ef3c`

Host Release runtime test SHA-256:
`7b9ef5e0084b9e3401db3029223ebabc6566883e832202b92a18ba7d488bca50`

Android package SHA-256:
`a77d217f0e094a54e0f5b6a20ab1580dfafe99008a49788af96cdd773cec62fd`

Android shipping library SHA-256:
`2dc726807164d28e366ae0e8a4883dc862eb60dab564b96b6ed9b4281e19098c`

## Boundaries

No network, credentials, ISO/media contents, ADB, device operation, UI,
leaderboard submission, or live RetroAchievements award was used.

The user will perform all gameplay navigation after the title screen. The later
manual acceptance must use normal gameplay and observe both the server-confirmed
in-app result and the account-side Casual unlock. M5H does not satisfy that
gate.

All delegated M5H agents were fresh task-only agents whose rollout metadata was
verified as `gpt-5.6-luna` with `max` effort.
