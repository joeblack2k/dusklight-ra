# Status

## Samenvatting

- Datum/tijd: 2026-08-06, Europe/Amsterdam
- Huidige fase: Phase 1 / M1A - schone Android ARM64-baselinebuild
- Baseline: igawa6 `v1.4.1-ds-2.6`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`
- Projecthistorie: M0B-bootstrapserie; actuele SHA via `git rev-parse HEAD`
- Buildstatus: M1A native en ARM64-debug-APK geslaagd
- Device status: M1A heeft geen ADB-, installatie-, launch- of andere apparaatmutatie uitgevoerd
- RA session teststatus: niet gestart
- Mappingcoverage: niet gestart
- Release readiness: niet beoordeeld

## Afgerond

- Root Git-ignore dekt discimages op iedere diepte, private state, signingmaterialen, buildoutput, private logs, private device captures en de buitenste vendor-clone roots.
- Secret guard weigert staged en tracked gitlinks, verwerkt staged typewijzigingen en controleert archive entries plus gestreamde gedecomprimeerde inhoud zonder waarden of paden te rapporteren.
- Unit-test gebruikt uitsluitend synthetische placeholders en representatieve verboden categorieen, waaronder archives en ongebruikelijke bestandsnamen.
- `tests/unit/test-bootstrap.sh` bewijst met uitsluitend tijdelijke lokale Git-repositories dat afwijkende HEADs/refs, recursive submodule-gitlinks en gewijzigde lockfiles worden geweigerd en behouden.
- `scripts/bootstrap.sh` maakt de vastgelegde werkmappen idempotent, beveiligt `docs/ra.md` vroegtijdig en valideert M0A-ignores; top-level dirty of verkeerd gepinde checkouts worden voor remote-, fetch- of checkoutmutaties geweigerd, en geinitialiseerde submodules worden voor sync/update tegen cached gitlinks gecontroleerd.
- Dusklight staat in de genegeerde checkout `src/dusklight/` op lokale branch `baseline/v1.4.1-ds-2.6`, exact commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`; remotes zijn `vendor=igawa6` en `upstream=TwilitRealm`.
- De verplichte recursive submodule is gematerialiseerd op `extern/aurora` commit `2b8de352d327b2c690bf701f7b7aba36d3a99b83`.
- rcheevos staat in de genegeerde checkout `third_party/rcheevos/` detached op `2ad0b8672f68a48148620164510b963039e49eb1`; annotated tag `v12.4.0` heeft object `7572a3b86e7dac4b2f053f4a21b7793af093e97b`.
- De Android-bron vereist NDK `29.0.14206865`; die ontbrekende, expliciet vereiste SDK-package is lokaal met `sdkmanager` geinstalleerd. Geen ander pakket is door M0B geinstalleerd.
- M1A bouwde de ongewijzigde Dusklight-preset `android-arm64` met target `dusklight`; het native product is ELF64 little-endian AArch64 `libmain.so`.
- M1A stage-de uitsluitend `arm64-v8a` met het ongewijzigde upstreamscript en bouwde de pinned Gradle-wrappertaak `:app:assembleDebug`; geen x86_64- of universal APK is gekopieerd.
- De baseline-APK behoudt application ID `dev.twilitrealm.dusk`, versie `1.4.1-ds-2.6` / `10401260`, min/target SDK `26` / `36`, debugstatus en launch activity `dev.twilitrealm.dusk.DuskLauncherActivity`.
- De baseline-APK is debug-ondertekend met APK Signature Scheme v2. De certificate SHA-256 en artifacthashes staan uitsluitend in het genegeerde M1A-bewijsrapport.

## Bevestigde pins en omgeving

- Dusklight: igawa6 `v1.4.1-ds-2.6` op commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`.
- rcheevos: annotated tag `v12.4.0`, tag object `7572a3b86e7dac4b2f053f4a21b7793af093e97b`, gepelde commit `2ad0b8672f68a48148620164510b963039e49eb1`.
- Host: macOS arm64 met Apple Clang 21.0.0, CMake 4.4.1, Python 3.14.6, JDK 17.0.20, Android NDK 29.0.14206865, SDK-Ninja 1.10.2 en ADB 1.0.41.
- Android SDK/CMake package 3.22.1 levert de geselecteerde Ninja; de source gebruikt de host-CMake 4.4.1, omdat de source minimaal CMake 3.25 vereist.
- M1A gebruikte Gradle wrapper 8.13 en Android SDK Build Tools 35.0.0. Gradle heeft dit vereiste Build Tools-package tijdens de officiele build opgelost.
- Rust/Cargo 1.97.1 komt uit de al aanwezige rustup-stable toolchain met target `aarch64-linux-android`; de Homebrew Rust-toolchain miste zijn lokale target-librarydirectory.
- `docs/ra.md` is aanwezig, genegeerd, mode `0600`; de inhoud is niet gelezen.

## Openstaande gates

- M1A baseline native build en ARM64-debug-APK zijn voltooid. rcheevos-build, discidentiteit, media-inspectie, RA-code, installatie en launch blijven buiten M1A en zijn niet gestart.
- Compressed CISO/RVZ-media vereisen later logische NOD-toegang; er is geen media-inhoud geinspecteerd.
- ADB is alleen read-only geverifieerd: AYN Thor, Android 13, `arm64-v8a`; geen APK- of apparaatmutatie binnen M0B.

## Securitystatus

- `ra.md` ignored: `docs/ra.md` is aanwezig, genegeerd, mode `0600`; de inhoud is niet gelezen.
- ISO ignored: regels dekken ISO, CISO en RVZ op iedere diepte.
- Secret scan: M0A scanner en synthetische regressietest aanwezig; M1A `--tree --artifacts` is geslaagd.
- Token storage: nog niet geimplementeerd; gepland voor Android Keystore.
- Production test flags absent: M1A gebruikte de ongewijzigde baselinepreset met `DUSK_ENABLE_SENTRY_NATIVE=OFF`; er zijn geen production-, Sentry- of credentialflags gezet.

## Artifactindex

- APK: `dusklight-v1.4.1-ds-2.6-baseline-arm64-debug.apk`, SHA-256 `dc1743590997d49d71c5a542a8dcb682dd4c2f199327208e4e7feba6e830aba7`, genegeerd onder `artifacts/apk/`.
- Mods: geen.
- Reports: `m1a-baseline-build.md`, genegeerd onder `artifacts/reports/`.
- Checksums: native `libmain.so` `1cafe4d0ca17c9d655648f8a94c55c3e8f1551951266ac6ed1bae240b3b0bf79`; staged/APK-library `ce576c23cbc4730229f906857b7a50942318ee1421e94f5090e43a5c3586c9e8`.
- Device captures: geen.

## Materiele keuze

- M0B gebruikt geen lockfile-generator of externe framework: `bootstrap.sh` herleidt de root via `docs/90-GOAL-PROMPT.md`, controleert release-tagobjecten rechtstreeks bij de remotes, bewaart lokale checkout- en lockfilewijzigingen door te stoppen, schrijft `versions.lock` atomair en draait daarna de root-secretguard.
- M1A behoudt de upstream CMake- en Gradle-commando's exact. Omdat de via `env-android.sh` gevonden Homebrew Rust geen lokaal `aarch64-linux-android` target had, koos de build uitsluitend de reeds geinstalleerde rustup-stable Cargo/Rustc via `PATH`; er is geen toolchain geinstalleerd, geen source aangepast en geen wrapper toegevoegd.
