# Status

## Samenvatting

- Datum/tijd: 2026-08-06, Europe/Amsterdam
- Huidige fase: Phase 2 / M2B - live RA-catalogussync geblokkeerd
- Baseline: igawa6 `v1.4.1-ds-2.6`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`
- Projecthistorie: M0B-bootstrapserie; actuele SHA via `git rev-parse HEAD`
- Buildstatus: M1A baseline en M1B default/dev Android-debugbuilds geslaagd; M1B bouwde ook de Android ARM64 full-tree en `template_mod_package`; M1C sloot template-mod en daadwerkelijke gameplay op het device af
- Device status: M1C gebruikte uitsluitend de bestaande development package `dev.dusklight.ra.dev`; de afwezige vendorpackage is niet geinstalleerd of aangeraakt
- RA catalogussyncstatus: M2B1 offline tooling is geaccepteerd; live catalogus- en aantalgate blijft open na twee niet-herhaalde eenmalige wrapperaanroepen
- Mappingcoverage: niet gestart
- Release readiness: niet beoordeeld

## Afgerond

- Root Git-ignore dekt discimages op iedere diepte, private state, signingmaterialen, buildoutput, private logs, private device captures en de buitenste vendor-clone roots.
- Secret guard weigert staged en tracked gitlinks, verwerkt staged typewijzigingen en controleert archive entries plus gestreamde gedecomprimeerde inhoud zonder waarden of paden te rapporteren.
- Unit-test gebruikt uitsluitend synthetische placeholders en representatieve verboden categorieen, waaronder archives en ongebruikelijke bestandsnamen.
- `tests/unit/test-bootstrap.sh` bewijst met uitsluitend tijdelijke lokale Git-repositories dat afwijkende HEADs/refs, recursive submodule-gitlinks en gewijzigde lockfiles worden geweigerd en behouden.
- `scripts/bootstrap.sh` maakt de vastgelegde werkmappen idempotent, beveiligt `docs/ra.md` vroegtijdig en valideert M0A-ignores; top-level dirty of verkeerd gepinde checkouts worden voor remote-, fetch- of checkoutmutaties geweigerd, en geinitialiseerde submodules worden voor sync/update tegen cached gitlinks gecontroleerd.
- Dusklight staat in de genegeerde vendorcheckout op lokale branch `feature/ra-development-package-v1`, exact commit `6616937e17dfcd81159c07131333c95de7447b4e`; remotes zijn `vendor=igawa6` en `upstream=TwilitRealm`.
- De verplichte recursive submodule is gematerialiseerd op `extern/aurora` commit `2b8de352d327b2c690bf701f7b7aba36d3a99b83`.
- rcheevos staat in de genegeerde checkout `third_party/rcheevos/` detached op `2ad0b8672f68a48148620164510b963039e49eb1`; annotated tag `v12.4.0` heeft object `7572a3b86e7dac4b2f053f4a21b7793af093e97b`.
- De Android-bron vereist NDK `29.0.14206865`; die ontbrekende, expliciet vereiste SDK-package is lokaal met `sdkmanager` geinstalleerd. Geen ander pakket is door M0B geinstalleerd.
- M1A bouwde de ongewijzigde Dusklight-preset `android-arm64` met target `dusklight`; het native product is ELF64 little-endian AArch64 `libmain.so`.
- M1A stage-de uitsluitend `arm64-v8a` met het ongewijzigde upstreamscript en bouwde de pinned Gradle-wrappertaak `:app:assembleDebug`; geen x86_64- of universal APK is gekopieerd.
- De baseline-APK behoudt application ID `dev.twilitrealm.dusk`, versie `1.4.1-ds-2.6` / `10401260`, min/target SDK `26` / `36`, debugstatus en launch activity `dev.twilitrealm.dusk.DuskLauncherActivity`.
- De baseline-APK is debug-ondertekend met APK Signature Scheme v2. De certificate SHA-256 en artifacthashes staan uitsluitend in het genegeerde M1A-bewijsrapport.
- M1B laat `DUSK_APPLICATION_ID` uitsluitend Gradle `applicationId` overschrijven. De namespace en volledig namespace-gekwalificeerde Java/JNI classnamen blijven `dev.twilitrealm.dusk`; standaardgedrag blijft package `dev.twilitrealm.dusk` met provider `dev.twilitrealm.dusk.documents`.
- M1B development APK gebruikt `dev.dusklight.ra.dev`, versie `1.4.1-ds-2.6-ra.0.1.0` / `1040126010`, provider `dev.dusklight.ra.dev.documents`, vaste launcherclass `dev.twilitrealm.dusk.DuskLauncherActivity`, alleen `arm64-v8a` en Android Debug/v2-signing.
- `DuskDocumentsProvider` bouwt beide DocumentsContract-authorities vanuit de runtime package identity; de debug dump receiver gebruikt eveneens de runtime package identity. De ADB-runbook broadcast is package-beperkt.
- M1B bouwde de bestaande officiële `template_mod_package` tegen de Android ARM64 full-tree. Het archive is ZIP-getest, bevat AArch64 code en de drie lifecycle exports. De huidige upstream ModSDK-packageopdracht bevat de identieke `android-aarch64.so` tweemaal; dit is gelogd maar niet buiten scope aangepast.
- M1B streamde uitsluitend `template_mod.dusk` naar private development-app storage via ADB stdin/run-as, startte alleen de development `DuskActivity` met Vulkan en zonder DVD/media, en behield PID-gefilterde geredigeerde log-, launch-, state- en screenshotcapturen als ignored private evidence met mode `0600`.
- M1B observeerde een koude development launch met actieve foreground process/provider en geen crash/ANR-marker. Daarna is uitsluitend de development package geforce-stopt; deze blijft geinstalleerd.
- M1C accepteerde de exact goedgekeurde `GZ2E01`/RA-discidentiteit. De geselecteerde CISO is read-only naar development-app external storage overgezet; host- en devicegrootte plus SHA-256 kwamen overeen zonder media- of padwaarden vast te leggen.
- M1C startte alleen de development `DuskActivity` met Vulkan, de goedgekeurde remote CISO en de bestaande `template_mod`. Geredigeerde logs bevestigen DVD-loading, template-modinitialisatie, succesvolle modinitialisatie en het starten van `main01`, zonder crash/ANR.
- M1C gebruikte de directe stage `F_SP103,0,0,-1` uitsluitend als baseline smoke. Een fysieke screenshot op display 0 toont speelbare Ordon-gameplay; daarmee zijn de template-mod- en daadwerkelijke-gameplaygate gesloten.
- M1C-telemetrie bevestigt display 4-selectie, gekoppelde aux presentation, dualscreen enabled, `hudReady` en `everPresented`. Iedere fysieke display-4-screencap bleef echter zwart en de voltooide debug-DUMP broadcast leverde geen screenshotbestand op. Dit is telemetrieproof, geen visuele companion-outputproof.
- Na M1C is uitsluitend de development package geforce-stopt. De development package en remote media blijven aanwezig; alle private M1C-evidence heeft mode `0600`.
- M2A pinte NOD `v2.0.0-alpha.10` op `dc18d2ff129f05228b8510ea092d8b24c290a49a` in de genegeerde `third_party/nod/` checkout. De bootstrap accepteert de expliciet geaccepteerde M1B Dusklight-commit read-only en initialiseert lege genegeerde checkoutdoelen niet langer als outer Git-worktree.
- M2A bouwde `tools/rhash-cli` offline met host-CMake/Ninja, rcheevos `v12.4.0` hashsubset en de gepinde NOD-FFI met NOD's statische compressiefeatures. Er is geen Dolphin-code, globale/deprecated rcheevos-filereadercallback of NOD-type in de herbruikbare hashgrens gebruikt.
- De container-agnostische `LogicalDiscView` installeert na iteratorinitialisatie alle vijf per-iterator callbacks. Callbackfouten zijn sticky, bounds-gecontroleerd en vullen de genegeerde readbuffer deterministisch met nul, zodat rcheevos na een fout geen ongedefinieerde bytes kan verwerken; een gegenereerde hash met enige callbackfout wordt verworpen.
- Synthetische adaptertests bewijzen de onafhankelijk berekende GameCube-MD5, gefragmenteerde exacte reads en fail-closed seek/read/EOF-fouten. CLI/selectorprocesstests bewijzen de exits 2/3/4/64, compact rode JSON, padredactie, private inputbestanden met exact mode `0600` zonder link/newline/NUL, prioriteit ISO/CISO/RVZ en conflictweigering.
- De read-only eindcontrole via de voltooide CLI bevestigde afzonderlijk voor één lokale CISO en één lokale RVZ: `GZ2E01`, `0d02d0c796d09d6df9109ffba0dca877`, `supported=true`. Er zijn geen mediapaden, titels of NOD-fouten gelogd.
- `scripts/select-disc.sh` scant bestanden onder maximaal twee directoryniveaus, geeft elk kandidaatpad uitsluitend via een tijdelijk private mode-`0600` inputbestand aan de CLI door, negeert andere geldige GameCube-identiteiten, vergelijkt alleen `GZ2E01`-identiteiten en kiest uitsluitend de exact ondersteunde identity. Het schrijft alleen de gekozen approved path naar `.state/private/disc-path` met mode `0600`; het scanbare rode bewijs staat atomair in `.state/disc-identity.json` en bevat geen pad.
- M2B1 voegt de afzonderlijke hosttool `tools/ra-catalog` toe. De vaste productieflow is uitsluitend login2 gevolgd door `fetch_game_sets` voor Game ID 3934; er is geen CLI/configuratie voor credentials, endpoint, game, output, session, ping, award, leaderboard-submit, Spectator of Hardcore.
- M2B1 gebruikt de publieke rcheevos requestbuilders/parsers met function/data sections en macOS dead-strip. De productie-audit met `nm` en `strings` bevestigde dat start-session, fetch-unlocks, ping, award en leaderboard-submit niet in de binary aanwezig zijn; er was geen marker-begrensde bron-slice nodig.
- M2B1 leest later uitsluitend het vaste `docs/ra.md` via een testbare credentialgrens met `O_NOFOLLOW`, regulier bestand/current UID/exact `0600`, 16 KiB-limiet en strikte UTF-8-labelparser. Deze milestone heeft `docs/ra.md` niet gelezen, geen netwerk gebruikt en geen gegenereerde catalogus in de projectboom gemaakt.
- M2B1 rendert catalogus, Markdown, stubs en vaste-label-diff onder een gecontroleerde tijdelijke map in `generated/`, draait daar de bestaande artifact-secret-scan en installeert daarna per bestand atomair met vierbestanden-rollback. De offline tests gebruiken uitsluitend synthetische placeholders en tijdelijke Git-fixtures; er zijn geen dynamische catalogusaantallen vastgelegd.
- De eerste live wrapperaanroep faalde voor transport omdat het private bestand uit twee kale niet-lege regels bestond. Dit genegeerde bestand is atomair genormaliseerd naar de gedocumenteerde gebruikers- en wachtwoordlabels met mode `0600`; daarna faalde de ene netwerkcapabele wrapperaanroep onder generieke diagnostiek en is niet herhaald. Er zijn geen catalogus- of stagingoutputs gemaakt. Er is geen session-, ping-, award- of leaderboard-submitpad aanwezig of uitgevoerd.
- M3A pin `feature/host-services-v1` op `1ab2d03e3c1946f3768fc0c836376ef1af0c1b86` voegt uitsluitend `HttpService@1` toe als offline generieke hostservice: de v1 C-ABI accepteert alleen bounded HTTPS GET/POST-descriptors, deep-copiet requestbytes, heeft een owner-bound monotone handle, een worker en game-thread completion pump, en onderdrukt caller callbacks op mod detach. De ingebouwde executor geeft asynchroon alleen `HTTP_RESULT_UNAVAILABLE` terug en doet geen DNS, netwerk of live-backendaanroep.
- De standalone `tests/hostservices` CMake/CTest-suite bouwt zonder fetch of installatie en bewijst de C-ABI-compilatie, ASCII-onafhankelijke header-token/foldingvalidatie, copy, GET/POST-preservation, FIFO, pump-thread callback, reentrancy, queued/running cancel, owner isolation, detach suppression, response ownership/limit, offline unavailable en active-shutdown join zonder callbackdelivery. De assert-based self-check undefinieert lokaal `NDEBUG`, zodat default, Debug en Release ieder binnen een externe 30-secondenlimiet dezelfde service calls uitvoeren. De bestaande Android ARM64 `dusklight` targetbuild is offline herconfigureerd met de lokaal aanwezige rustup-stable toolchain, target-libs en cached symgen en is geslaagd zonder deploy/device.
- De M3A-diff, nieuwe `mods/svc/http*.o` production objects en standalone test artifacts bevatten geen van de expliciet verboden RA/protocol/test markers. De gekoppelde bestaande gamebinary bevat wel pre-M3A `GZ2E01` asset/ISO-validation strings uit de accepted baseline; dit is als baseline-inhoud geverifieerd en niet als M3A capability geclaimd.
- M3B pin `feature/host-services-v1` op `13bf0618864d03eb080120c542ea29d38fc990bc` bindt de bestaande M3A-worker aan Dusklights synchrone transport. De v1 C-ABI, handles, lifecycle en worker blijven ongewijzigd. De publieke `HttpService`-grens weigert niet-zichtbare URLbytes en headerwaarden buiten HTAB/printbare ASCII; de coretests dekken controls, spatie, obs-text en malformed UTF-8 bytes. Redirectconversie gebeurt alleen voor POST op 301/302/303; fake Java-transport bewijst dat redirected GET zijn `Content-*` headers behoudt.
- Frisse default/Debug/Release hostservices CMake/CTest-gates slaagden offline met de lokale Unix Makefiles-generator (Ninja was niet lokaal beschikbaar). De macOS NSURLSession- en lokale libcurl-compiles slaagden. De offline Android `:app:assembleDebug`-gate compileerde de gewijzigde Java en slaagde zonder ADB. WinHTTP is bron-geaudit: time-outs worden vóór send/receive/query/read op `httpRequest` ververst. Er was geen lokale Windows cross-compiler of runtime voor een build- of runtimeclaim.
- M3C pin `feature/host-services-v1` op `e07b33ffe50ab00031ccd6788b2de66539466857` voegt `PersistentStorageService@1` toe zonder HostService-, loader-, HTTP- of template-modwijziging. De vier synchrone calls zijn read, owner-aware free, write en remove. De service gebruikt alleen de actieve `ConfigPath/mod_storage/<portable mod id>`-namespace, met 240/64-byte padlimieten, 2 MiB waarde, 16 MiB/256-file quota, envelope-integriteit, no-follow/reparse-controles en temp/backup-recovery onder een globale mutex. Userpaden zijn lowercase om case-aliasen te voorkomen; read/remove creëren geen parents en write doet quota-accounting voor parentcreatie.
- De finale standalone hostservices default/Debug/Release CTest-gates bouwden en draaiden ieder binnen een externe 30-secondenalarmgrens: vier tests groen, waaronder het werkelijk uitgevoerde C-testmod dat via de publieke persistent-storage-tabel schrijft, leest, freed en verwijdert en een broncheck voor de Windows-handle/replacementpaden. De Android ARM64 native `dusklight`-target herbouwde de nieuwe persistent-storage-productieobjecten vanuit de bestaande cache. Geen bootstrap-wrapper, ADB, install, launch of nieuwe dependency is gebruikt.
- De M3C-diff, de twee nieuwe productieobjecten en de standalone storage-testbronnen zijn gescand op RA/game/account/protocolmarkeringen; er is geen nieuwe capability aangetroffen.
- Een extra, niet benodigde `scripts/bootstrap.sh --offline`-aanroep overschreed eerder de no-ADB-grens via de bestaande `report_adb_target`: `adb get-state` en drie read-only `adb shell getprop`-aanroepen. Er zijn geen install, launch, writes of device-mutaties uitgevoerd en daarna is geen ADB-commando meer gebruikt.
- Een eerdere read-only Sol-reviewer heeft per vergissing `model-harness detect` uitgevoerd. Dit raadpleegde alleen de lokale modelcatalogus op `192.168.2.32`, muteerde geen workspace of device en is geen acceptatiebewijs. Deze aanroep is niet herhaald.

## Bevestigde pins en omgeving

- Dusklight: igawa6 `v1.4.1-ds-2.6` op commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`.
- rcheevos: annotated tag `v12.4.0`, tag object `7572a3b86e7dac4b2f053f4a21b7793af093e97b`, gepelde commit `2ad0b8672f68a48148620164510b963039e49eb1`.
- NOD: lightweight tag `v2.0.0-alpha.10`, commit `dc18d2ff129f05228b8510ea092d8b24c290a49a`.
- Host: macOS arm64 met Apple Clang 21.0.0, CMake 4.4.1, Python 3.14.6, JDK 17.0.20, Android NDK 29.0.14206865, SDK-Ninja 1.10.2 en ADB 1.0.41.
- Android SDK/CMake package 3.22.1 levert de geselecteerde Ninja; de source gebruikt de host-CMake 4.4.1, omdat de source minimaal CMake 3.25 vereist.
- M1A gebruikte Gradle wrapper 8.13 en Android SDK Build Tools 35.0.0. Gradle heeft dit vereiste Build Tools-package tijdens de officiele build opgelost.
- Rust/Cargo 1.97.1 komt uit de al aanwezige rustup-stable toolchain met target `aarch64-linux-android`; de Homebrew Rust-toolchain miste zijn lokale target-librarydirectory.
- `docs/ra.md` is aanwezig, genegeerd, mode `0600`; de inhoud is niet gelezen.

## Openstaande gates

- M2B1 offline catalogustooling is geaccepteerd. De M2B live catalogussync en dynamische aantallen blijven open na de niet-herhaalde initiële pre-transportfout en de niet-herhaalde netwerkcapabele generieke fout; runtime `DiscService`, RA-core, Android-integratie en elke session-, ping-, award- of leaderboardactie blijven buiten scope.
- M3B sluit de generic HTTP-transportbinding voor `HttpService@1`. WinHTTP build/runtimebewijs blijft platformafhankelijk open, tenzij lokaal al een compiler beschikbaar is; geen RA-catalogus-, session-, ping-, award- of leaderboardpad is toegevoegd of uitgevoerd.
- M3C heeft macOS-coretestbewijs en Android ARM64-native buildbewijs. De bestaande macOS-productioncache kan niet bouwen omdat zijn Ninja-programma ontbreekt; er is niet geherconfigureerd om fetch te vermijden. Windows-reparse/replacementgedrag is brongeimplementeerd maar hier niet met Windows compiler/runtime uitgevoerd.
- De vendor package `dev.twilitrealm.dusk` was voor en na M1C afwezig volgens package metadata. Daarom blijft coexistence van beide package identities/provider authorities een externe open gate; M1C heeft de vendor package niet geinstalleerd of aangeraakt.
- De companion visual gate blijft open: display-4-telemetrie is aanwezig, maar elke fysieke display-4-capture was zwart en de debug-DUMP broadcast leverde geen screenshotbestand op. Visuele companion-output is niet aangetoond.

## Securitystatus

- `ra.md` ignored: `docs/ra.md` is aanwezig, genegeerd, mode `0600`; de inhoud is niet gelezen.
- ISO ignored: regels dekken ISO, CISO en RVZ op iedere diepte.
- Secret scan: M0A scanner en synthetische regressietest aanwezig; M1B en M1C `--staged --tree --artifacts` zijn geslaagd. Artifact mode scant ordinary local evidence onder de twee private evidence roots inhoudelijk, maar blijft media, signingmateriaal, credential/nested-private namen, symlinks, onleesbare bestanden, ongeldige archives, archive-memberovertredingen en secretcontent weigeren. Staged/tracked private paden blijven geblokkeerd.
- Token storage: nog niet geimplementeerd; gepland voor Android Keystore.
- Production test flags absent: M1A gebruikte de ongewijzigde baselinepreset met `DUSK_ENABLE_SENTRY_NATIVE=OFF`; er zijn geen production-, Sentry- of credentialflags gezet.

## Artifactindex

- APK: `dusklight-v1.4.1-ds-2.6-baseline-arm64-debug.apk`, SHA-256 `dc1743590997d49d71c5a542a8dcb682dd4c2f199327208e4e7feba6e830aba7`, genegeerd onder `artifacts/apk/`.
- APK: `dusklight-ra-dev-v1.4.1-ds-2.6-ra.0.1.0-arm64-debug.apk`, SHA-256 `f0f8dcd0b509cde22a119a4785ec940ff27381797cf08cf5c46ef406afe90280`, genegeerd onder `artifacts/apk/`.
- Mods: `template_mod.dusk`, SHA-256 `8ee41859ade23e875f356084107c52a24f1f289e0a39fb788d756699519cd5bd`, genegeerd onder `artifacts/mods/`.
- Reports: `m1a-baseline-build.md`, `m1b-dev-package-device.md` en `m1c-approved-disc-device.md`, genegeerd onder `artifacts/reports/`.
- Reports: `m3c-persistent-storage-service.md`, genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `358f81d80f3e10c1fd056d0f3ed6ef6bdb1e7b575686778ce5c4d11cd0449b89`.
- Checksums: native `libmain.so` `1cafe4d0ca17c9d655648f8a94c55c3e8f1551951266ac6ed1bae240b3b0bf79`; staged/APK-library `ce576c23cbc4730229f906857b7a50942318ee1421e94f5090e43a5c3586c9e8`.
- Device captures: M1B en M1C private, mode `0600`; geredigeerde PID-log-, launch-, state-, telemetrie- en screenshotcapturen.

## Materiele keuze

- M0B gebruikt geen lockfile-generator of externe framework: `bootstrap.sh` herleidt de root via `docs/90-GOAL-PROMPT.md`, controleert release-tagobjecten rechtstreeks bij de remotes, bewaart lokale checkout- en lockfilewijzigingen door te stoppen, schrijft `versions.lock` atomair en draait daarna de root-secretguard.
- M1A behoudt de upstream CMake- en Gradle-commando's exact. Omdat de via `env-android.sh` gevonden Homebrew Rust geen lokaal `aarch64-linux-android` target had, koos de build uitsluitend de reeds geinstalleerde rustup-stable Cargo/Rustc via `PATH`; er is geen toolchain geinstalleerd, geen source aangepast en geen wrapper toegevoegd.
- M1B gebruikt een afzonderlijke development package identity in plaats van een vendorpackage te vervangen. De provider en debug dump action volgen runtime package identity zodat beide APKs naast elkaar kunnen bestaan wanneer de vendorpackage werkelijk aanwezig is. De M1B devicegate houdt de feitelijke vendor-afwezigheid zichtbaar en vult die niet aan door installatie of launch.
- M2A gebruikt NOD uitsluitend achter de hosttool-adapter; de hashgrens kent alleen `LogicalDiscView`. De hostbuild gebruikt NOD's eigen statische compressiefeatures omdat de standaard macOS-linkvariant een niet-geinstalleerde `libzstd` vereiste. Online bootstrap voert voor de gepinde checkout `cargo fetch --locked` uit; `tests/unit/test-rhash-repro.sh` bewijst daarna een offline hostbuild/CTest met dezelfde verse geisoleerde Cargo-cache. Dit houdt de build offline na bootstrap en voegt geen aparte dependency toe.
- M2B1 gebruikt geen rcheevos-fork of handmatige source-slice: de normale pinned API-bronnen worden met function/data sections gebouwd en de macOS-linker verwijdert de niet-bereikbare protocolsecties. Definitionhashes zijn CommonCrypto SHA-256 over exact na JSON-unescaping gekopieerde UTF-8 bytes tot de eerste NUL; geen trim, normalisatie of newlineconversie.
