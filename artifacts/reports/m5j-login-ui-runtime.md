# M5J RA login UI and runtime persistence

RA runtime commit: `21ffc90`

Dusklight package fix commit: `d651efbdcc`

## Scope

M5J adds the shipping Mods-window login path to `ra-core`.

The shipping mod now requires `UiService@1`. Its panel contains a normal
username control, a setter-only `UI_CONTROL_SECRET` password control, a sign-in
button, and persistent status text. The password has no getter or config
binding. Runtime password storage is bounded and wiped when replaced, after
request construction, on invalidation, provider detach, shutdown, and
generation exhaustion.

Sign-in is enabled only on the creator thread for the core mod context while an
exact `NeedsAuthentication` session has a provider, account state,
orchestrator, login transport, nonempty credentials, and a valid approved game
hash. Requests use the accepted M5I rcheevos `login2` protocol and transport.
Only one request may be in flight.

Transport completions enter a mutex-protected, generation-filtered single-slot
inbox and are consumed only by `RuntimeCore::update`. Rejected, unavailable,
malformed, stale, duplicate, detached, and late shutdown completions cannot
replace the account. A successful completion rechecks the current runtime
state before storing the account through `AccountState` and
`SecretStorageService`, then restarts the existing orchestrator/catalog flow.

Initialization constructs the login transport before registering the UI panel,
so no fallible initialization remains after the panel stores its runtime
pointer.

The shared Dusklight ModSDK package command no longer adds a native library
twice. The Android package now contains exactly one `mod.json` and one
`android-aarch64.so`.

## Primary verification

- Final Default build and full CTest: PASS, 13/13.
- Final Release build and full CTest: PASS, 13/13.
- Final ASan+UBSan focused runtime/login CTest: PASS, 3/3.
- Final TSan focused runtime/login CTest: PASS, 3/3.
- Android ARM64 `ra-core_package`: PASS.
- Android package duplicate-path check: PASS, no duplicate entries.
- Android shipping library: ELF 64-bit ARM aarch64.
- Shipping library contains the Host, Disc, HTTP, persistent storage, secret
  storage, and UI service IDs plus the RA award export ID.
- Shipping string check found no Spectator, test-transport, fact-injection, or
  mock-transport marker. The two Hardcore response-field strings are inherited
  rcheevos catalog/start-session fields used by the existing Casual unlock-list
  union; no Hardcore mode or switch exists.
- `git diff --check`: PASS.
- `scripts/check-no-secrets.sh --tree`: PASS.
- `scripts/check-no-secrets.sh --artifacts`: PASS.
- `scripts/check-no-secrets.sh --staged`: PASS.
- Fresh task-only Luna Max review
  `019fe1df-a535-7330-b490-1dae77060b1f`: `VERDICT: SHIP`.
- Reviewer rollout metadata verified `model=gpt-5.6-luna` and `effort=max`.

Android ARM64 package SHA-256:
`a82a55aa5d55fc95d0c26dc8b45b45b53471ed7f6f37b9bc9a7cf9df65e1586e`

Android ARM64 shipping library SHA-256:
`47455d7431815f60e70a41cc86cfebadfb497f02ac21b571fc3a476dbb685a3a`

Release runtime test SHA-256:
`84676fc8f04d80b7fcb09a480c6336ebe80c14f802753816d886e79f2787107b`

Default runtime test SHA-256:
`a503c08c7ad3453f80f2b214cb26fd9e38a2fb4f6b63b79620bcf0d610d6a78f`

## Boundaries

No network, credentials, ISO/media contents, ADB, device operation, live
RetroAchievements endpoint, or gameplay was used.

M5J proves the local shipping login UI, secure request handoff, account
persistence, and catalog restart boundary. It does not provide current Game
3934 provider/catalog data, the `tp-gz2e01-ra.dusk` provider package, a signed
APK, physical AYN Thor behavior, or a server-confirmed achievement.

The user will perform all gameplay navigation after the title screen. Final
manual acceptance must use normal gameplay and observe both the
server-confirmed in-app result and the account-side Casual unlock. These gates
remain open and must not be inferred from local tests.

No Terra agent was used.
