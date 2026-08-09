# Status

## 0.26.0 release candidate

De actuele 0.26.0 provider en Android ARM64 packages zijn lokaal gebouwd en
gecontroleerd. Bron- en buildbewijs is groen; de Debug-package is met `install
-r` op Thor bijgewerkt en bundled gesmoked.

## Samenvatting

- Cross-platform RA-addon: de bron ondersteunt zowel de legacy Dusklight-SDK als de moderne
  `sdk/`-metadata-SDK. Disc-, HTTP-, persistent-, secret-, UI- en logservices zijn optioneel;
  ontbrekende opslag valt terug op addon-lokale plain files (eerste versie, zonder encryption).
  Legacy `18/18` CTests, moderne packages tegen PR #2289 en `upstream/main` zonder secret-storage-
  PR zijn lokaal gebouwd; beide moderne packages bevatten `mod.json` plus
  `lib/macos-arm64/mod.so`.

- Datum/tijd: 2026-08-09, Europe/Amsterdam
- Huidige fase: ARM64 0.26.0 release candidate; de dev-app is met `install -r`
  bijgewerkt van 0.1.2/code `1040126012` naar 0.1.3/code `1040126013`, met
  behoud van data
- Baseline: igawa6 `v1.4.1-ds-2.6`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`
- Projecthistorie: M0B-bootstrapserie; actuele SHA via `git rev-parse HEAD`
- Buildstatus: volledige RA CTest-suite 18/18 groen; alle 311 declared
  validation trace paths zijn exact-set uitgevoerd met positieve en negatieve
  semantic tests; provider package 0.26.0 en Android ARM64 zijn groen
- Mappingcoverage: `server=149 implemented=0 live-ready=149 blocked=0
  unmapped=0`; echte catalogusmapping 398928 is via offline RuntimeCore fact
  acceptance duurzaam geaccepteerd
- Android packaging: Debug en Release bundelen exact `ra-core.dusk` plus
  `tp-gz2e01-ra.dusk` als byte-identieke assets; DuskActivity extraheert
  transactioneel naar app-private opslag voor `SDL_main`; zonder `--mods`
- Debug artifact: `artifacts/apk/dusklight-ra-dev-v1.4.1-ds-2.6-ra.0.1.3-arm64-debug.apk`,
  package `dev.dusklight.ra.dev`, code `1040126013`; SHA staat in het private
  build-manifestrapport
- Signed local candidate: `artifacts/apk/Dusklight-RA-1.4.1-ds-2.6-ra.0.26.0-rc1-arm64.apk`,
  package `dev.dusklight.ra`, code `1040126261`, alleen ARM64, lokale
  kandidaat-RSA-sleutel, v2/v3 geverifieerd; niet production-signed
- Device/live status: user stond killen expliciet toe. Bundled launch met het
  exacte ISO-argument, Vulkan en `--develop`, zonder `--mods`; geen
  gameplay-input, screenshot of navigatie. Foreground `DuskActivity` PID
  `30373`; GZ2E01, Vulkan Qualcomm, provider `0.26.0`, exact
  `2/2 mod(s) active`, geen crash/ANR. Gameplay/login/toast/counter en
  serverbevestigde Casual-unlock blijven user-owned gates

## Afgerond

- De actuele Game 3934-catalogus is via de officiele Web API gesynchroniseerd:
  149 core-achievements. De publieke `MemAddr`-MD5 wordt via een geteste
  MD5-naar-SHA-256-identiteitsbrug aan dezelfde definitie gekoppeld als de
  private emulatorcatalogus. Deze route levert geen leaderboards; M8 claimt
  daarom nul leaderboardmappings.
- `tp-gz2e01-ra.dusk` is een afzonderlijke loadable mod voor 149
  serverdefinities: 0 zijn `implemented` en 149 zijn
  `RA_MAPPING_LIVE_READY`; 0 zijn `blocked` en 0 zijn `unmapped`. Provider
  versie 0.26.0 levert deze actuele coverage. `mappings.json` is de enige
  bron voor ID, definitierevisie en live-status; een driftcheck bewaakt het
  gegenereerde C++-register.
- Android ARM64 packages `ra-core.dusk` en `tp-gz2e01-ra.dusk` bevatten elk
  exact een native library en de drie lifecycle-exports. De development-APK
  gebruikt uitsluitend `arm64-v8a`, application ID `dev.dusklight.ra.dev` en
  versie `1.4.1-ds-2.6-ra.0.1.3` / `1040126013` in Debug; de Release candidate
  is `1.4.1-ds-2.6-ra.0.26.0-rc1` / `1040126261`.
- Historische 0.1.2/provider 0.25.0 external-modsmoke: de bestaande
  development-app is zonder uninstall bijgewerkt. De goedgekeurde GZ2E01-disc
  bleef staan; beide RA-mods zijn in een afzonderlijke schone launchmap
  geplaatst en kwamen device-side byte-identiek overeen. Fysieke logs
  bevestigden toen GZ2E01, Vulkan en `2/2 mod(s) active`; dit is geen bewijs
  voor de huidige bundled 0.26.0 packages. Er is geen game-input gestuurd.
- Actuele bundled smoke: na de eerste `3/3`-run is uitsluitend stale
  `files/mods/template_mod.dusk` verwijderd; `files/mods` bevat nu nul
  `.dusk`-bestanden. App-private hashes waren exact `ra-core`
  `cfe596275f2a472f5fc522df8a579ca919141f320e65d48c8b28d862c777392f` en `tp`
  `13bc4ea33cab0d22a66c0ef96ed687ef93a2613cec87ad6a3e0c59e8854f2614`.
  Het vendor-package was voor en na afwezig en onaangeraakt. Er was geen
  expliciete runtime-logmarker voor 149; de exacte device provider-packagehash
  is gelijk aan het lokaal geteste/gegenereerde 149/149-package. Dit claimt
  geen live unlock.
- M7B voegt in het bestaande `ra-core.dusk` Mods-paneel naast de loginstatus
  een afzonderlijke sessiestatus toe. Alle twaalf `SessionState`-waarden hebben
  een directe tekstmapping; onbekende waarden tonen fail-closed `Blocked`.
  Paneelhandles worden pas na twee geslaagde tekstregistraties opgeslagen en
  build/update behouden de bestaande creator-thread- en contextcontrole.
- M7B Default, Debug en Release CTests zijn ieder 17/17 groen; de gerichte
  runtimetest is groen onder ASan+UBSan, TSan en warnings-as-errors. Android
  ARM64 Release bouwde zonder testtargets, bevat exact een native library en
  exporteert alleen de vijf lifecycle-symbolen. De gecombineerde secretscan en
  verse Luna Max-review `019fe25b-e113-7222-b0c6-e414b03f1fe5` zijn groen.
  Er is geen netwerk, credential-, media-, ADB-, install-, launch-,
  live-endpoint- of gameplayactie uitgevoerd.
- M7A voegt standalone pingprotocol-, transport- en schedulerlibraries toe
  zonder `RuntimeCore`- of shippinglink. De publieke pinned rcheevos-builder
  accepteert alleen Game 3934, de goedgekeurde hash, lege rich presence en
  Casual `hardcore=0`. De transportbridge serialiseert een in-flight request,
  begrenst request/response, onderdrukt stale callbacks en gebruikt
  lock-order-veilige callbackbarriers bij invalidatie en off-thread destructie.
  De scheduler vereist een externe monotone framecounter, wacht eerst 30 en
  daarna 120 seconden, vereist framevoortgang en voorkomt na pause/resume
  retries of inhaalstorms.
- M7A Debug en Release CTests zijn ieder 17/17 groen; ASan+UBSan 3/3, TSan
  2/2, warnings-as-errors en Android ARM64 Release zijn groen. De Android
  shipping `ra-core.so` is byte-identiek aan baseline `81c422a` en exporteert
  nog exact vijf lifecycle-symbolen; verse Luna Max-review gaf
  `VERDICT: PASS`. Er is geen netwerk, credential-, media-, ADB-, install-,
  launch-, live-endpoint- of gameplayactie uitgevoerd.
- M7C verbindt de bestaande ping scheduler met shipping `RuntimeCore` zonder
  extra ABI-import: actieve sessies sturen na 30 seconden en daarna iedere
  120 seconden een Casual-ping. De runtime registreert veilig alleen ping-,
  fact- en awarduitkomsten; credentials en request bodies worden niet gelogd.
  De gerichte hosttests zijn 4/4 groen (session, runtime, award scheduler en
  ping scheduler), Android ARM64 Release bouwde opnieuw en de package met
  SHA-256 `b4259c9bf3daf445a8dbec8029c8f985b3b061924a80019e5cf96ef0563425c4`
  staat op de Thor. Live RA-pingacceptatie blijft nog te bevestigen nadat de
  gebruiker vanaf het titelscherm zelf de game start.
- M6A voegt uitsluitend een C++17 `tp_provider_core` static library en gerichte
  hosttest toe. De kern bezit maximaal 64 events, vereist monotone sequence en
  actuele session generation, verwerkt de volledige eventqueue voor één
  consistente snapshot, ondersteunt expliciete state-on-load en abandonneert
  attempts bij save-load of generation reset. Edge-, state- en attemptfacts
  bevatten geen achievement-ID en krijgen een 32-byte SHA-256 over vijf
  length-prefixed velden. Ongeldige volgorde, generation, evidence, rule,
  snapshot of queuecapaciteit blokkeert zonder gedeeltelijke fact.
- M6A Default en Release CTests zijn ieder 14/14 groen. De gerichte providercore
  is daarnaast groen onder ASan+UBSan en TSan en compileert offline voor Android
  ARM64 Release. De buildgraph bevat alleen `tp_provider_core`, geen loadable
  TP-modtarget. Er is geen netwerk, credential-, media-, ADB-, install-,
  launch- of gameplayactie uitgevoerd.
- M5J maakt `UiService@1` verplicht voor shipping `ra-core`, registreert een
  Mods-windowpaneel met username, setter-only `UI_CONTROL_SECRET`, sign-in en
  status, en consumeert generatiegebonden logincompletions uitsluitend in
  `RuntimeCore::update`. Een succesvolle login wordt pas na een actuele
  `NeedsAuthentication`-controle via `AccountState` opgeslagen en start daarna
  de bestaande catalogusflow. Default/Release 13/13, ASan+UBSan/TSan 3/3,
  Android ARM64 package, secretscans en verse Luna Max-review zijn groen.
- De generieke Dusklight ModSDK-packagefout is in `d651efbdcc` gecorrigeerd:
  iedere native modlibrary komt nog exact eenmaal in het `.dusk`-archief.
- M5K bouwde de actuele host met
  `FETCHCONTENT_FULLY_DISCONNECTED=ON`, stage-de alleen `arm64-v8a` en draaide
  Gradle `:app:assembleDebug --offline`. De APK gebruikt
  `dev.dusklight.ra.dev`, versie `1.4.1-ds-2.6-ra.0.1.1` / `1040126011`,
  correcte providerauthorities en geldige Android Debug/v2-signing.
- Root Git-ignore dekt discimages op iedere diepte, private state, signingmaterialen, buildoutput, private logs, private device captures en de buitenste vendor-clone roots.
- Secret guard weigert staged en tracked gitlinks, verwerkt staged typewijzigingen en controleert archive entries plus gestreamde gedecomprimeerde inhoud zonder waarden of paden te rapporteren.
- Unit-test gebruikt uitsluitend synthetische placeholders en representatieve verboden categorieen, waaronder archives en ongebruikelijke bestandsnamen.
- `tests/unit/test-bootstrap.sh` bewijst met uitsluitend tijdelijke lokale Git-repositories dat afwijkende HEADs/refs, recursive submodule-gitlinks en gewijzigde lockfiles worden geweigerd en behouden.
- `scripts/bootstrap.sh` maakt de vastgelegde werkmappen idempotent, beveiligt `docs/ra.md` vroegtijdig en valideert M0A-ignores; top-level dirty of verkeerd gepinde checkouts worden voor remote-, fetch- of checkoutmutaties geweigerd, en geinitialiseerde submodules worden voor sync/update tegen cached gitlinks gecontroleerd.
- Dusklight staat in de genegeerde vendorcheckout op lokale branch
  `feature/host-services-v1`, exact commit
  `d651efbdcc7f583e8cb01f3afa7c3acde2fbdcdd`; remotes zijn `vendor=igawa6`
  en `upstream=TwilitRealm`.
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
- M1B bouwde de bestaande officiële `template_mod_package` tegen de Android ARM64 full-tree. Het archive is ZIP-getest, bevat AArch64 code en de drie lifecycle exports. De toen waargenomen dubbele native package-entry is later generiek gecorrigeerd in `d651efbdcc`.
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
- M3D correction pin `feature/host-services-v1` op `f5d4dfd9580d3963b72b2bbd7988742ddcce5383` behoudt de bevroren get/owner-aware free/put/remove ABI en sluit de owner-buffergrens: free wist uitsluitend de trusted allocatiegrootte, ook wanneer caller `ResourceBuffer.size` naar nul of oversized muteert. Portable mod-ID's zijn overal lowercase `[a-z0-9_]` labels, maximaal 240 bytes totaal en 64 bytes per label. Niet-Android blijft uitsluitend `UNAVAILABLE`.
- M3E voegt `DiscService@1` toe als read-only adapter op Aurora's ene actieve logische disc: `get_info` levert raw zes-byte ID/NUL, logical size en nonzero generation; `read_at` valideert expected generation en exacte bounds zonder pad, source-kind, write of tweede handle. Aurora serialiseert global-disc lifecycle en absolute I/O, en callback-herintrede gebeurt na unlock.
- Frisse standalone hostservices default/Debug/Release CTest-runs waren ieder 10/10 groen binnen een externe 30-secondenalarmgrens. De nieuwe C-testmod roept de werkelijke `g_discModule`-tabel aan, voert `get_info` uit en voert vervolgens generation-afgeleide zero-size `read_at` uit; de C++-contracttest dekt daarnaast output-clearing, elke resultmapping, forwarding en null/contextgrenzen. Dit is hostcontractbewijs, geen Android-package- of devicebewijs.
- Primary heeft de volledige image-backed Aurora-DVD-binary onder een 30-secondenalarm uitgevoerd: 36/36 tests groen, inclusief alle bestaande DVD-regressies en de M3E transition-, bounds-, concurrency- en reentrant-callbackcontracttests; dit is host-CISO-bewijs, geen APK-, device- of finale-Sol-acceptatie.
- M3D-identiteit blijft SHA-256 van exact ASCII-domain `dev.twilitrealm.dusklight.secret_storage.identity.v1` plus little-endian length-prefixed runtime application ID, mod-ID en key. De JCE-core mappt nu `InvalidKeyException` uit encrypt/decrypt naar `KEY_INVALIDATED`; een host-JCE invalid-AES-key regressie bewijst dit. De JNI-laag heeft expliciete put/remove-ariteit, maakt ook voor empty put een bytearray, wist elke gecreëerde Java-waarde-array vóór release op alle foutpaden, mapt een mislukte payload-read altijd naar `UNAVAILABLE`, en wist elke pending exception na een JNI-call vóór de volgende JNI-operatie.
- Android metadata gebruikt `AtomicFile.openRead` met regular-artifact checks: aanwezige legacy `.bak` wordt door AtomicFile hersteld vóór de bounded read, base wint alleen stale `.new`, en `.new` alleen wordt verwijderd/not-found. Dit is Android bron-/compile-audit plus fake metadata-state-tests, geen Android-runtime recoverybewijs. Aliasdelete verifieert postcondition absence.
- De Debug source-set bevat uitsluitend de nonexported bootstrapprovider en parser. De vaste run-as script schrijft frame atomair en triggert daarna dezelfde provider via `/system/bin/content` met de gevalideerde package als positioneel `$1`; de fake-ADB-test bewijst providertrigger, foutpropagatie, 64KiB-, 241-byte-total- en 65-byte-label-rejection vóór ADB en dat de synthetische payload alleen in captured stdin-frame voorkomt, niet in argv/environment/stdout/stderr of een productie-hostbestand. Offline Debug-APK's met development-ID bevatten provider/markers; de twee Release-APK's met public-ID hebben in merged manifest en alle `classes*.dex` geen provider/parser/authority/frame/cache-marker.
- Frisse standalone default/Debug/Release hostservices CMake/CTest-runs waren ieder 9/9 groen. Ze omvatten C-table roundtrip, trusted native owner/fail-closed/unavailable, Java JCE identity/envelope/invalid-key/state-machine/concurrency, 128/129-byte debug-parsergrenzen, fake-ADB en Android-source checks. Primary voerde de bestaande `build.ninja` ARM64 compile-command voor final `f5d4dfd` uit, gevolgd door de bestaande lokale `libmain.so` link/symgen-command, zonder CMake-regeneratie, dependency-update of network-capable tool; object- en libraryhashes staan afzonderlijk in het M3D-rapport. APK-manifest/DEX-bewijs dekt alleen Java Debug/Release source-setisolatie, niet native-service-APK-integratie. Er zijn geen echte ADB-, install-, launch- of devicecalls uitgevoerd.
- Een extra, niet benodigde `scripts/bootstrap.sh --offline`-aanroep overschreed eerder de no-ADB-grens via de bestaande `report_adb_target`: `adb get-state` en drie read-only `adb shell getprop`-aanroepen. Er zijn geen install, launch, writes of device-mutaties uitgevoerd en daarna is geen ADB-commando meer gebruikt.
- M4F3 integreert account-, catalogus-, protocol- en orchestratorcomponenten in shipping `ra-core.dusk`, met exact vijf service-imports, `HttpService@1.1`-timeoutsemantiek, transactionele providerregistratie en generatiegebonden catalogus- en startsessiontransporten. Frisse Default/Debug/Release CTests waren 7/7 groen; de catalogustransporttest slaagde na de finale testcorrectie normaal, onder ASan+UBSan en onder TSan. Android ARM64 Release bouwde met `BUILD_TESTING=OFF` en bevatte nul tests. Host en Android exporteren exact vijf lifecycle-symbolen, hebben byte-identieke dubbele packageleden en verschillen van M4F2. De tree-, staged- en artifactsecretscans, diffcheck en frisse Luna Max-review waren groen. Geïntegreerde Dusklight-commit: `c2d45a57eb8e0cda03f0c0a9cce44df67622b42f`; rootcommit via `git rev-parse HEAD`; privaat bewijsrapport `artifacts/reports/m4f3-runtime-wiring.md`, mode `0600`.
- M5H linkt de geaccepteerde awardprotocol-, transport- en schedulerlagen in shipping `ra-core`. Alleen een Fresh online Active sessie krijgt na exacte load en reconciliation één creator-thread scheduler; OfflineActive verstuurt niets. Timeout/ambiguity retryt niet in dezelfde generatie, verse sessies mogen na reconciliation herstellen, en een permanente awardfout stopt alleen awardverzending zonder gameplay te blokkeren. Default, Debug en Release waren elk 11/11 groen; gerichte ASan+UBSan en TSan elk 3/3; Android ARM64 build/package, vijf exports, geen leaderboard-submitimplementatie en verse Luna Max-review waren groen. Dit is lokaal fake-HTTP/buildbewijs, geen live server-, device- of gameplaybewijs.
- Een eerdere read-only Sol-reviewer, de M3E read-only lead en de M4F3 Luna Max-reviewer hebben ieder per vergissing één `model-harness detect` uitgevoerd. Zij raadpleegden uitsluitend de lokale modelcatalogus, muteerden geen workspace of device en zijn geen acceptatiebewijs. Na de M4F3-review zijn geen verdere model-harness-aanroepen uitgevoerd.

## Bevestigde pins en omgeving

- Dusklight: igawa6 `v1.4.1-ds-2.6` op commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`.
- rcheevos: annotated tag `v12.4.0`, tag object `7572a3b86e7dac4b2f053f4a21b7793af093e97b`, gepelde commit `2ad0b8672f68a48148620164510b963039e49eb1`.
- NOD: lightweight tag `v2.0.0-alpha.10`, commit `dc18d2ff129f05228b8510ea092d8b24c290a49a`.
- Host: macOS arm64 met Apple Clang 21.0.0, CMake 4.4.1, Python 3.14.6, JDK 17.0.20, Android NDK 29.0.14206865, SDK-Ninja 1.10.2 en ADB 1.0.41.
- Android SDK/CMake package 3.22.1 levert de geselecteerde Ninja; de source gebruikt de host-CMake 4.4.1, omdat de source minimaal CMake 3.25 vereist.
- M1A gebruikte Gradle wrapper 8.13 en Android SDK Build Tools 35.0.0. Gradle heeft dit vereiste Build Tools-package tijdens de officiele build opgelost.
- Rust/Cargo 1.97.1 komt uit de al aanwezige rustup-stable toolchain met target `aarch64-linux-android`; de Homebrew Rust-toolchain miste zijn lokale target-librarydirectory.
- `docs/ra.md` is aanwezig, genegeerd en mode `0600`; catalogustooling heeft
  het veilig geparseerd en geen waarden gelogd.

## Actuele openstaande gates

- Fysieke bundled smoke bevestigt GZ2E01, Vulkan Qualcomm, twee actieve mods
  en provider 0.26.0. De `149/149`-relatie is package-hash evidence gelijk
  aan het lokaal geteste/gegenereerde package, geen runtime-logmarker en geen
  live-unlockbewijs.
- Login, gameplay na de titel, lokale toast/counter en serverbevestigde
  Casual-unlock zijn user-owned open gates.
- De lokale Release candidate is met de kandidaat-RSA-sleutel via v2/v3
  ondertekend en geverifieerd, maar is niet production-signed.

## Historische milestonegrenzen

- M5C implementeert de standalone durable-intent lifecycle: DUSKINT v1 hergebruikt
  de bestaande state-byte met `Queued=0`, `Confirmed=1` en
  `BlockedDefinitionChanged=2`. Alleen Queued intents kunnen worden toegevoegd;
  creator-thread reconciliation bevestigt remote-unlocks, behoudt alleen exact
  gematchte mapping-revisies als Queued en blokkeert overige niet-bevestigde
  intents. Writes zijn transactioneel en maximaal één per reconciliation.
  M5C blijft offline en buiten provider, publieke award-ABI, HTTP, transport,
  runtime/shipping, Android-device, retry, catalogussync en UI.

- M5A levert alleen de standalone generic `ra_core_intent_store` library en hosttest.
  Frisse Default/Debug/Release CTests waren elk 8/8 groen; de gerichte test was groen onder
  ASan+UBSan en TSan, en Android ARM64 bouwde de standalone library met nul testtargets. De
  Release shipping-binary bleef byte-identiek aan M4F3. Persistent intent durability is
  per account/game/hash geisoleerd en codec- en transactietestbaar, maar nog niet aangesloten
  op provider, publieke `submit_fact`,
  HTTP, scheduler/retry, reconciliation, live catalogus, runtime/shipping, Android-device of
  awardtransport.

- M2B1 offline catalogustooling is geaccepteerd. De M2B live catalogussync en dynamische aantallen blijven open na de niet-herhaalde initiële pre-transportfout en de niet-herhaalde netwerkcapabele generieke fout; runtime `DiscService`, RA-core, Android-integratie en elke session-, ping-, award- of leaderboardactie blijven buiten scope.
- M3B sluit de generic HTTP-transportbinding voor `HttpService@1`. WinHTTP build/runtimebewijs blijft platformafhankelijk open, tenzij lokaal al een compiler beschikbaar is; geen RA-catalogus-, session-, ping-, award- of leaderboardpad is toegevoegd of uitgevoerd.
- M3C heeft macOS-coretestbewijs en Android ARM64-native buildbewijs. De bestaande macOS-productioncache kan niet bouwen omdat zijn Ninja-programma ontbreekt; er is niet geherconfigureerd om fetch te vermijden. Windows-reparse/replacementgedrag is brongeimplementeerd maar hier niet met Windows compiler/runtime uitgevoerd.
- M3D heeft source-, hosttest-, cached ARM64-native build- en APK-isolatiebewijs. Een ongewijzigde offline `:app:assembleRelease` blijft open: de lokale Gradle-cache mist `com.android.tools.lint:lint-gradle:31.13.2`. De offline Release-package/manifest/DEX-check is uitgevoerd met alleen de drie lint-vital-taken uitgesloten; er is niet gefetcht. Fysieke Android Keystore-persistentie/invalidation, AtomicFile `.bak`/`.new` recovery, debug-provider runtime-call en Release in-app login blijven expliciet open.
- M4A is bewust alleen host-side protocolkernbewijs. `.dusk` package/ABI, HTTP/transport/live sessie, device-integratie, catalogus, opslag, queue, provider, UI, ping en award blijven open en zijn niet geimplementeerd of uitgevoerd.
- M4B levert de offline `ra-core.dusk` runtime activation shell: een provider-slot, read-only state, HostService@2/DiscService@1 imports, GameCube logical-disc hashworker en game-thread completionvalidatie. De bounded M4A split houdt de start-session code alleen in `ra_core_start_session`, terwijl runtime/package alleen `ra_core_state` linken. Frisse default/Debug/Release host CTests waren 2/2 groen met de zes M4A- en negen runtimegroepen; host Release en Android ARM64 packages hebben uitsluitend de vijf lifecycle exports, alleen `mod.json` plus de bekende identieke dubbele platform-library entry, en schone focused capabilityscans. De verse Android package-only configuratie met `BUILD_TESTING=OFF` bevat geen testtargets. Private bewijsrapport `m4b-ra-core-runtime-shell.md` staat genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `c388fd08a5f2fae109345af07ef7936d4f2687ae0d4cec80e0188736b7e66293`.
- M4C voegt uitsluitend de concrete `StartSessionTransport` aan de test-only `ra_core_start_session`-library toe. De bridge valideert Casual `h=0`, gebruikt een lokale fake `HttpService@1`-tabel in hosttests en blijft buiten `ra-core.dusk`; een gedeelde dispatch-state plus verwijderd opaque registry-token maakt late cancel-callbacks na bridge-destruction een no-op zonder `SessionCore`-mutatie, terwijl de dispatchmutex destructor-return synchroniseert met callbacks die al dispatch hebben gevonden. Registry-ID-uitputting post exact een fail-closed completion in plaats van `StartingSession` te laten hangen. Verse Default/Debug/Release `2/2`, ASan+UBSan- en TSan destruction/concurrentie/exhaustiontests en Android package-only builds zijn groen; er is geen package-import, runtime-wiring, account-, catalogus-, opslag-, queue-, fact-, ping-, UI- of award-uitvoering toegevoegd. Primaire verificatie en verse Sol-review blijven expliciet open.
- M4D voegt uitsluitend de standalone `ra_core_account_state` static library met een host-only SecretStorage C-table fake toe. De creator-thread-only state bewaart één fixed move-only record onder `account.v1`, valideert exact de little-endian `DUSKRA1` v1-recordgrens, wist vaste RAM/scratchbuffers via volatile writes en mappt alle acht storage-resultaten zonder automatische remove. De library blijft buiten `ra-core.dusk`; frisse Default/Debug/Release CTests waren ieder 3/3 groen, de accounttest slaagde onder ASan+UBSan en TSan, en Android ARM64 Release met `BUILD_TESTING=OFF` bouwde de standalone library plus package zonder testtargets. Extracted host/Android shipping libraries hadden de onveranderde hashes `26fc1dfa265285d6b8d9f7b3020f77bfc53c278abb46393e29a011a8f0c5e672` en `b0a22f035f5988fb6a2930e2456f2ec139a681707fe9b8984671f90ceb0e45f4`. Private bewijsrapport `m4d-account-state.md` is genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `f2634b53911cef2f218a578fbafd693fc9870a6ee1decc0562862e0e355a0ff0`. Primaire verificatie en verse Sol-review blijven open.
- M4E voegt uitsluitend de standalone `ra_core_catalog_state` static library met een host-only PersistentStorage C-table fake toe. De creator-thread-only state bewaart één strikt canonieke, getypeerde `DUSKCAT` v1-snapshot voor Game ID 3934 onder `catalog/game-3934.v1`; definitions blijven exacte nonempty NUL-vrije bytes en alle tekst-, URL-, count-, ordering- en 2 MiB-grenzen zijn fail-closed. Achievement- en leaderboard-ID's delen één globale item-ID-namespace, de unieke core-set vereist minstens één achievement en PersistentStorage-minorversies vanaf de gevraagde minor blijven compatibel. Load/store/remove-fouten bewaren de huidige RAM-state en voeren geen automatische remove uit. Frisse Default/Debug/Release packagebuilds en CTests waren ieder 4/4 groen; na primaire review slaagden de gerichte catalogtests opnieuw in alle drie modi en onder ASan+UBSan en TSan. Android ARM64 Release met `BUILD_TESTING=OFF` bouwde de standalone library plus package zonder testtargets. De dubbele package-entries waren byte-identiek, imports bleven exact HostService@2 plus DiscService@1, exports bleven de vijf lifecycle-symbolen en de host/Android shipping hashes bleven `26fc1dfa265285d6b8d9f7b3020f77bfc53c278abb46393e29a011a8f0c5e672` en `b0a22f035f5988fb6a2930e2456f2ec139a681707fe9b8984671f90ceb0e45f4`. `versions.lock` houdt nog de historische M3C vendorpins; de expliciet geaccepteerde actieve M4E-pins zijn gebruikt en de lock is buiten scope niet gewijzigd. Private bewijsrapport `m4e-catalog-state.md` staat genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `07d7942871c5148af68c20e3653052404702fdbe0dd3113ebdb5198cb888ea90`. Dit is implementatie- en testbewijs; primaire verificatie en verse Sol-acceptatie blijven open.
- M4F1 deelt de maximaal 1 MiB raw-enum JSON-preflight tussen `ra-catalog` en een nieuwe standalone protocoladapter. De adapter bouwt uitsluitend de vaste `r=achievementsets`-form voor tokenaccount en Game ID 3934, voert geen HTTP uit, accepteert alleen niet-lege 2xx-responses, valideert enumwaarden, NUL-escapes, ge-escapete objectlidnamen en onafgesloten objecten vóór de publieke rcheevos-parser en deep-copiet alle geleende velden naar `CatalogSnapshot`. De gedeelde C++17 SHA-256 vervangt CommonCrypto voor exact unescaped definition-bytes; de mapping gate verifieert voor iedere core-achievement het opgeslagen digest opnieuw tegen de bytes, is core-only, heeft maximaal 4096 mappings en rapporteert per mapping matched/missing/changed/duplicate/non-core. `ra-core.dusk` blijft byte-identiek aan M4E met exact HostService@2/DiscService@1 imports en vijf lifecycle exports. Frisse Default/Debug/Release CTests waren ieder 5/5 groen; de nieuwe protocoltest slaagde onder ASan+UBSan en TSan; Android ARM64 Release met `BUILD_TESTING=OFF` rapporteerde 0 tests. Private bewijsrapport `m4f1-catalog-protocol.md` staat genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `77a91d9e3584ee4b5f1399bf71fc8c629f60d95708c4fcf8a7a277138f52caa1`.
- M4F2 voegt uitsluitend `ra_core_session_orchestrator` toe, los van `ra-core.dusk`. De creator-thread orchestrator valideert exact Game ID 3934, de vaste hash en 1..4096 mappings; hij leest account/cache, bouwt een bestaande catalogrequest en probeert altijd eerst netwerktransport. Alleen de eerste actuele 2xx-response die parser, mappinggate en cataloguswrite doorloopt is `Fresh` en levert een standalone start-session epoch. Alleen `Unavailable`/`Timeout` kunnen een in dezelfde begin-aanroep volledig gematchte cache naar award-inactive `OfflineActive` brengen. Ambigue responses, cancel, parser/gate/storefouten en ongeldige completions blokkeren zonder cacheverwijdering. De workerinbox is generatiegebonden en invalidate/shutdown wissen die vóór de `SessionCore`-generatiemutatie. M4F3 transportcallback-lifetime, echte HTTP-uitvoering, runtime/shipping wiring en imports blijven open.
- M5E implementeert uitsluitend de standalone offline award-protocolcore en een gefocuste hosttest. De bounded builder gebruikt de publieke pinned rcheevos award API, exacte game-identiteit, hardcore=0, vaste formvalidator en bestaande `OwnedRequest`-wipe. De responseclassifier onderscheidt awarded/already-awarded/transient/permanent/invalid zonder transport, scheduler, runtime, UI, provider of `IntentStore`-mutatie. Network, device, shipping en live awardbewijs zijn bewust niet getest.
- M5E-correctie houdt het private bewijs uitsluitend in `artifacts/reports/m5e-award-protocol.md` (mode `0600`, SHA-256 `3ad7de61ae6161733692f0ec270892d1dd0e21e6eb7db83b07f64e576ac04a07`); primaire Default/Debug/Release, ASan+UBSan, TSan, Android ARM64, dependency-, export-, capability- en secretacceptance is groen; verse Luna Max-review gaf `SHIP` zonder blokkerende bevindingen.
- M5F voegt uitsluitend de standalone `ra_core_award_transport` bridge over `HttpService@1` toe. Exact één gevalideerde M5E Casual-request kan in flight zijn; synchrone afwijzing en pre-backend `UNAVAILABLE` zijn `NotSent`, geldige HTTP-responses zijn `Response`, en iedere geaccepteerde onzekere of malformed uitkomst blijft `Ambiguous`. Opaque registry-tokens, gedeelde dispatch-state en mutexsynchronisatie maken invalidate, late callbacks en gelijktijdige destruction bounded zonder `IntentStore`-mutatie. De library blijft buiten RuntimeCore en shipping. Primaire Default/Debug/Release waren elk 10/10 groen, Release voerde 94 always-active checks uit, ASan+UBSan/TSan en Android ARM64 standalone builds slaagden, shipping libraries bleven byte-identiek aan M5E en verse Luna Max-review gaf `VERDICT: SHIP`. Private bewijs: `artifacts/reports/m5f-award-transport.md`, mode `0600`, SHA-256 `d84d75cc1b65f8c6b76bf7e8fd8f72c5438fd44a1db08412203b6b5275625fb5`. Runtime/scheduler, netwerk, device en handmatige normale gameplay na het titelscherm blijven open.
- De vendor package `dev.twilitrealm.dusk` was voor en na M1C afwezig volgens package metadata. Daarom blijft coexistence van beide package identities/provider authorities een externe open gate; M1C heeft de vendor package niet geinstalleerd of aangeraakt.
- De companion visual gate blijft open: display-4-telemetrie is aanwezig, maar elke fysieke display-4-capture was zwart en de debug-DUMP broadcast leverde geen screenshotbestand op. Visuele companion-output is niet aangetoond.

## Securitystatus

- `ra.md` ignored: `docs/ra.md` is aanwezig, genegeerd en mode `0600`. Alleen
  de catalogustool heeft het lokaal geparseerd; geen credentialwaarde is
  gelogd, gegenereerd, naar Android gekopieerd of in een artifact opgenomen.
- ISO ignored: regels dekken ISO, CISO en RVZ op iedere diepte.
- Secret scan: M0A scanner en synthetische regressietest aanwezig; M1B en M1C `--staged --tree --artifacts` zijn geslaagd. Artifact mode scant ordinary local evidence onder de twee private evidence roots inhoudelijk, maar blijft media, signingmateriaal, credential/nested-private namen, symlinks, onleesbare bestanden, ongeldige archives, archive-memberovertredingen en secretcontent weigeren. Staged/tracked private paden blijven geblokkeerd.
- Token storage: `SecretStorageService@1` en `AccountState` zijn aangesloten op
  de shipping M5J-loginflow; alleen het token en accountmetadata worden
  opgeslagen, niet het wachtwoord. Fysieke Keystore-persistentie blijft een
  devicegate.
- Production test flags absent: M1A gebruikte de ongewijzigde baselinepreset met `DUSK_ENABLE_SENTRY_NATIVE=OFF`; er zijn geen production-, Sentry- of credentialflags gezet.

## Artifactindex

- APK: `dusklight-v1.4.1-ds-2.6-baseline-arm64-debug.apk`, SHA-256 `dc1743590997d49d71c5a542a8dcb682dd4c2f199327208e4e7feba6e830aba7`, historische baseline, genegeerd onder `artifacts/apk/`.
- APK: `dusklight-ra-dev-v1.4.1-ds-2.6-ra.0.1.0-arm64-debug.apk`, SHA-256 `f0f8dcd0b509cde22a119a4785ec940ff27381797cf08cf5c46ef406afe90280`, historisch, genegeerd onder `artifacts/apk/`.
- APK: `dusklight-ra-dev-v1.4.1-ds-2.6-ra.0.1.1-arm64-debug.apk`, SHA-256 `6b0e3a80729c737af669ce633726b3617adac77ac24505dea0507137dffd8644`, historische M5K development host, genegeerd onder `artifacts/apk/`.
- APK: `dusklight-ra-dev-v1.4.1-ds-2.6-ra.0.1.2-arm64-debug.apk`, SHA-256 `26cb8258afeb53d8762912c63fe8b8776a9497b1695148d4b3bdcd920ec50554`, historische development host die nog op Thor draait, genegeerd onder `artifacts/apk/`.
- APK: `dusklight-ra-dev-v1.4.1-ds-2.6-ra.0.1.3-arm64-debug.apk`, SHA-256 `fc9439f89ee9a075cdf47a9bae34db0880a603f30984bcadd9b6ec277fb6cec3`, huidige bundled Debug, niet geinstalleerd, genegeerd onder `artifacts/apk/`.
- APK: `Dusklight-RA-1.4.1-ds-2.6-ra.0.26.0-rc1-arm64.apk`, SHA-256 `738655ea2e5a132415ba750b0f15d5b0bfbd088a0f2847a932c85c41c9e02113`, huidige lokale candidate-signed ARM64 RC, niet production-signed of geinstalleerd, genegeerd onder `artifacts/apk/`.
- Mods: `template_mod.dusk`, SHA-256 `8ee41859ade23e875f356084107c52a24f1f289e0a39fb788d756699519cd5bd`, genegeerd onder `artifacts/mods/`.
- Mods: `ra-core.dusk`, SHA-256 `cfe596275f2a472f5fc522df8a579ca919141f320e65d48c8b28d862c777392f`, huidige Android ARM64 RA-core-package, genegeerd onder `artifacts/mods/`.
- Mods: `tp-gz2e01-ra.dusk`, SHA-256 `13bc4ea33cab0d22a66c0ef96ed687ef93a2613cec87ad6a3e0c59e8854f2614`, huidige provider 0.26.0 met 149 live-ready mappings, niet fysiek gesmoked, genegeerd onder `artifacts/mods/`.
- Mods: `tp-gz2e01-ra-v0.3.0-35-mappings.dusk`, SHA-256 `7f98035bbd80f731902d8b3fc3b596839c4073235c248a43132e7fb0190d46c4`, eerdere niet-gedeployde 35-mappingkandidaat met packageversie `0.3.0`.
- Mods: `tp-gz2e01-ra-v0.4.0-45-mappings.dusk`, SHA-256 `57c75947c61d7b08136ce8fbe2e89821e73f8479ce3d3fb000285f0607747a03`, eerdere niet-gedeployde 45-mappingkandidaat met packageversie `0.4.0`, mode `0600`.
- Mods: `tp-gz2e01-ra-v0.5.0-57-mappings.dusk`, SHA-256 `41ee0c6cc8f581c2be35ab131700bcec9da96808f590bd5d0039276a68ce5879`, eerdere niet-gedeployde ARM64-kandidaat met packageversie `0.5.0`, mode `0600`.
- Mods: `tp-gz2e01-ra-v0.7.0-59-mappings.dusk`, SHA-256 `8861d0d7d3be62006a29f7d1edd620ccc5ae685d2ed70700bd99bdc260ad7c73`, eerdere niet-gedeployde ARM64-kandidaat met packageversie `0.7.0`, mode `0600`.
- Mods: `tp-gz2e01-ra-v0.9.0-81-mappings.dusk`, SHA-256 `c2e8e452955315e8e4616ec0448e57cb1fe73fba9917c3f93ba021a994b82fe1`, eerdere niet-gedeployde ARM64-kandidaat met packageversie `0.9.0`, mode `0600`.
- Mods: `tp-gz2e01-ra-v0.10.0-86-mappings.dusk`, SHA-256 `12f4827ddb7c3d57694dd92fee1b3a21c8896934f4ef974f0254b0c7a09b1875`, eerdere niet-gedeployde ARM64-kandidaat met packageversie `0.10.0`, mode `0600`.
- Reports: `m1a-baseline-build.md`, `m1b-dev-package-device.md` en `m1c-approved-disc-device.md`, genegeerd onder `artifacts/reports/`.
- Reports: `m3c-persistent-storage-service.md`, genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `358f81d80f3e10c1fd056d0f3ed6ef6bdb1e7b575686778ce5c4d11cd0449b89`.
- Reports: `m3d-secret-storage-service.md`, genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `9db5ba65bd151fe45dc05a55029a43c4a9efacc29b8c41a9984a19620f62b6f2`.
- Reports: `m4a-ra-core-session-kernel.md`, genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `92c52e5cebfdc351e804bc029bf27afef877578846476c2b0e12b772b39cdb0e`; M4A-correctie wist volledige request-payloads en weigert generation-overflow zonder herhaalde mutatie.
- Reports: `m4d-account-state.md`, genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `f2634b53911cef2f218a578fbafd693fc9870a6ee1decc0562862e0e355a0ff0`.
- Reports: `m4e-catalog-state.md`, genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `07d7942871c5148af68c20e3653052404702fdbe0dd3113ebdb5198cb888ea90`.
- Report: `m5e-award-protocol.md`, genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `3ad7de61ae6161733692f0ec270892d1dd0e21e6eb7db83b07f64e576ac04a07`.
- Report: `m5g-award-scheduler.md`, genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `afae4e6523bcf4388dfa28cffa54a3896d86a55ac6d67b0b2a31e5b1723fce63`; verse Luna Max-review `019fe15d-6e71-7d53-adc8-9d08317b5710` gaf `VERDICT: SHIP`.
- Report: `m5h-runtime-awards.md`, genegeerd onder `artifacts/reports/`, mode `0600`, SHA-256 `9224f99a0baac04e592570261d79cd4d9918bd0583d1eb8ea64ca081529d1c51`; verse Luna Max-review `019fe16f-e1e9-7ac3-9423-71edb7febc5e` gaf `VERDICT: SHIP`.
- Report: `m5i-login-protocol-transport.md`, mode `0600`; verse Luna Max-review `019fe1a9-e670-7af2-829b-98b3737802c2` gaf `VERDICT: SHIP`.
- Report: `m5j-login-ui-runtime.md`, mode `0600`, SHA-256 `5d0d6555daecb588289005dd9373b4a3052ebe9ed844c144163ed56f161d8c8b`; verse Luna Max-review `019fe1df-a535-7330-b490-1dae77060b1f` gaf `VERDICT: SHIP`.
- Report: `m5k-offline-development-package.md`, mode `0600`, SHA-256 `beba8615bd21f525725a9c9bfb84bcd7cd9f4adddd7165d23ffd786df9ef569b`, bevat de historische M5K APK/modchecks en externe blockers.
- Report: `m6a-tp-provider-foundation.md`, mode `0600`, bevat de netwerkloze
  providercore-, host-, sanitizer-, Android- en fail-closed-gates; geen
  `tp-gz2e01-ra.dusk`-artifact is gemaakt.
- Report: `m6b-provider-adapter-blocked.md`, mode `0600`, legt de
  catalogusafhankelijke observergrens en de geverifieerde hervatroute vast.
- Report: `m7a-ping-capability.md`, mode `0600`, SHA-256
  `f7eb1365540d491a3c1f5ec0e219bfd8170a36e311b50134ee4659afb20b0b6b`;
  bevat protocol-, timing-, callback-lifetime-, sanitizer-, Android- en
  shipping-isolatiebewijs.
- Report: `m7b-session-status-ui.md`, mode `0600`, SHA-256
  `ab4363fe446ce65cbbfa1e8ed2b50bc97c8f6cb1919a5cd52f29cca028df7efc`;
  bevat state-, UI-handle-, sanitizer-, Android-, ABI- en
  architectuurgrensbewijs.
- Checksums: M3D current native `build/android-arm64/libmain.so` `1a9288523db6c3b55c4be6b4120801866ffc2c7979df11d7ad719548148a9988`; M3D current staged/APK ARM64-library `936de9e03849ed2f91e1ff1ee2a2a6b9737e91df6fa4804e48eb4d6444b2e477`.
- Device captures: M1B en M1C private, mode `0600`; geredigeerde PID-log-, launch-, state-, telemetrie- en screenshotcapturen.

## Materiele keuze

- De Thor-testbuild gebruikt voor release 1 direct de enige ondersteunde
  identiteit: USA `GZ2E01`, Game ID 3934 en de bestaande goedgekeurde
  providerhash als protocolidentiteit. De Android-runtime leest of hasht de
  disc niet; de hashworker blijft uitsluitend bereikbaar in de hosttestbuild
  via `RA_CORE_HASH_TEST_MODE`. Op de echte Thor is zonder ISO-controle
  zichtbaar bevestigd: `Signed in` en groen
  `RA-sessie: USA GZ2E01 - Klaar om te spelen`.

- De RA-implementatie blijft `ra-core.dusk`; TP-observers en mappings blijven
  de afzonderlijke `tp-gz2e01-ra.dusk`. De Dusklight-fork bevat alleen
  generieke hostvoorzieningen die een mod niet zelf via een ontbrekende ABI kan
  verkrijgen: HTTP, persistente opslag, Android-backed geheime opslag,
  logische-disc-toegang, veilige secret-UI en deterministische mod-packaging.
  Er staat geen RA-protocol-, account-, catalogus-, sessie-, award-, ping-,
  provider- of TP-gameplaylogica in Dusklight.
- M0B gebruikt geen lockfile-generator of externe framework: `bootstrap.sh` herleidt de root via `docs/90-GOAL-PROMPT.md`, controleert release-tagobjecten rechtstreeks bij de remotes, bewaart lokale checkout- en lockfilewijzigingen door te stoppen, schrijft `versions.lock` atomair en draait daarna de root-secretguard.
- M1A behoudt de upstream CMake- en Gradle-commando's exact. Omdat de via `env-android.sh` gevonden Homebrew Rust geen lokaal `aarch64-linux-android` target had, koos de build uitsluitend de reeds geinstalleerde rustup-stable Cargo/Rustc via `PATH`; er is geen toolchain geinstalleerd, geen source aangepast en geen wrapper toegevoegd.
- M1B gebruikt een afzonderlijke development package identity in plaats van een vendorpackage te vervangen. De provider en debug dump action volgen runtime package identity zodat beide APKs naast elkaar kunnen bestaan wanneer de vendorpackage werkelijk aanwezig is. De M1B devicegate houdt de feitelijke vendor-afwezigheid zichtbaar en vult die niet aan door installatie of launch.
- M2A gebruikt NOD uitsluitend achter de hosttool-adapter; de hashgrens kent alleen `LogicalDiscView`. De hostbuild gebruikt NOD's eigen statische compressiefeatures omdat de standaard macOS-linkvariant een niet-geinstalleerde `libzstd` vereiste. Online bootstrap voert voor de gepinde checkout `cargo fetch --locked` uit; `tests/unit/test-rhash-repro.sh` bewijst daarna een offline hostbuild/CTest met dezelfde verse geisoleerde Cargo-cache. Dit houdt de build offline na bootstrap en voegt geen aparte dependency toe.
- M2B1 gebruikt geen rcheevos-fork of handmatige source-slice: de normale pinned API-bronnen worden met function/data sections gebouwd en de macOS-linker verwijdert de niet-bereikbare protocolsecties. Definitionhashes zijn CommonCrypto SHA-256 over exact na JSON-unescaping gekopieerde UTF-8 bytes tot de eerste NUL; geen trim, normalisatie of newlineconversie.
- M4A compileert alleen `rc_compat.c`, `rc_util.c`, `rc_api_common.c` en `rc_api_user.c`; `rc_api_runtime.c` en alle award/leaderboardimplementatie blijven buiten de hostbinary. De kernel gebruikt uitsluitend publieke startsession builder/parser-API's, houdt worker-completions onder een mutex vast en muteert ze pas op de creator/game-thread.
- M5B voegt ABI-minor 2 toe met append-only `RaFactSubmission` en ABI-veilige parallelle provider-metadata: `RaMappingDefinition` blijft exact v1/40 bytes. Een creator-thread kan in uitsluitend een verse online `Active`-sessie een gevalideerd providerfeit lokaal naar de bestaande `IntentStore` kopieren en duurzaam schrijven voordat `MOD_OK`; er is geen awardtransport.
- M5G is geaccepteerd als standalone `AwardScheduler` bovenop de bestaande awardtransportlaag. De scheduler gebruikt alleen vaste game-ID/hash en Casual (`h=0`), houdt maximaal een poging en een in-flight request per verse sessiegeneratie bij, slaat toekomstige intents zonder starvation over en bevestigt uitsluitend `Awarded`/`AlreadyAwarded` duurzaam. Default, Debug, Release, sanitizers, offline Android en shipping-isolatie zijn groen. RuntimeCore/provider/shipping wiring, netwerk/devicebewijs en de ingame-test door de gebruiker blijven latere gates.
- M5H houdt awardfouten los van gameplay: een permanent protocolresultaat, ongeldige schedulerstate of mislukte durable confirmation vernietigt alleen de scheduler voor de huidige sessiegeneratie. De intent blijft Queued en kan pas na reconciliation in een verse online sessie opnieuw worden geprobeerd. Er is geen timer, backoff, UI, ABI- of schema-uitbreiding toegevoegd.
- M6A bouwde bewust geen lege of synthetische TP-mod. `RaAwardService@1`
  vereiste echte mapping-ID's en definition-hashes; zonder de toen nog
  ontbrekende actuele officiele Game 3934-catalogus zou registratie misleidend
  of onveilig zijn. De mapping-onafhankelijke providercore werd in die
  milestone afzonderlijk getest.
- M6B voegt geen speculatieve snapshotadapter toe. `GameService@1` is alleen
  een ABI-marker en `HookService@1` kan wel concrete symbolen haken, maar de
  keuze voor state, edge of attempt en het benodigde bewijs volgt uit de
  officiele achievementdefinition. Zonder die input zou zelfs een technisch
  correcte gamehook mogelijk het verkeerde feit bewijzen.
- M7A blijft bewust buiten `ra-core.dusk`. De huidige runtime heeft nog geen
  gezaghebbende frame-progressbron en bereikt alleen via catalog-backed
  sessionreconciliatie een echte online `Active`-state. Een synthetische teller
  of ping vanuit `OfflineActive` zou de timingclaim vervalsen. Daarom compileert
  en test M7A de volledige capability voor host en Android, terwijl live wiring
  wacht op catalogus, provider en echte gameframe-integratie.
