# M5K offline Android development package

Outer RA commits: `21ffc90`, `24a2646`

Dusklight commits: `423050155f`, `d651efbdcc`

## Scope

M5K assembles the current Android ARM64 development host and the accepted M5J
`ra-core` mod without network-dependent Gradle resolution, ADB, installation,
device control, credentials, or media access.

The host contains the accepted `UiService@1.1` secret-control support. The
separate `ra-core.dusk` package imports `UiService@1`, provides the shipping
Mods-window username/password login flow, and contains no provider or generated
Game 3934 mapping data.

The native Android cache was explicitly reconfigured with
`FETCHCONTENT_FULLY_DISCONNECTED=ON` and rebuilt from already populated local
dependencies. CMake continues to print its provider labels as "Fetching", but
the disconnected cache setting prevents FetchContent network population. The
resulting native library bytes were unchanged. Gradle ran with `--offline`.

## Artifacts

Development APK:
`artifacts/apk/dusklight-ra-dev-v1.4.1-ds-2.6-ra.0.1.1-arm64-debug.apk`

APK SHA-256:
`6b0e3a80729c737af669ce633726b3617adac77ac24505dea0507137dffd8644`

RA core mod:
`artifacts/mods/ra-core.dusk`

RA core mod SHA-256:
`a82a55aa5d55fc95d0c26dc8b45b45b53471ed7f6f37b9bc9a7cf9df65e1586e`

Unstripped native host library SHA-256:
`5005a34b10c0ed08145761356431492fc687109e33400102d8d1069af6716d88`

Staged and APK-contained native host library SHA-256:
`0cdee4c54ad2b2908a624211e94673d9f69d984811720992fa01ec99c5cc4998`

## Verification

- Native `dusklight` Android ARM64 build: PASS.
- Native cache: `FETCHCONTENT_FULLY_DISCONNECTED=ON`.
- Gradle `:app:assembleDebug --offline`: PASS.
- Application ID: `dev.dusklight.ra.dev`.
- Version: `1.4.1-ds-2.6-ra.0.1.1` / `1040126011`.
- APK native ABI: exactly `arm64-v8a`.
- Launch activity: `dev.twilitrealm.dusk.DuskLauncherActivity`.
- Documents provider authority: `dev.dusklight.ra.dev.documents`.
- Debug secret-bootstrap provider: nonexported and development-ID scoped.
- APK Signature Scheme v2: verified with one Android Debug signer.
- APK-contained `libmain.so`: byte-identical to the staged stripped library.
- `ra-core.dusk`: exactly one `mod.json` and one `android-aarch64.so`.

## Open gates

The following required inputs do not exist locally:

- `generated/ra-game-3934.json`;
- current official achievement and leaderboard counts and definitions;
- reviewed definition hashes and mapping revisions;
- `tp-gz2e01-ra.dusk`;
- positive and negative trace fixtures for the complete official core set.

These values cannot be guessed or synthesized. Catalog synchronization requires
the official service and private credentials. Provider implementation requires
the resulting current official definitions and a separate evidence review for
each mapping.

The APK and `ra-core.dusk` were not installed or launched. The user owns all
game navigation after the title screen. Physical AYN Thor acceptance, visible
login/catalog/session state, normal-play achievement detection, server
confirmation, and account-side Casual unlock remain open.

This is an installable debug development package, not a signed release
candidate and not a complete RetroAchievements gameplay build.
