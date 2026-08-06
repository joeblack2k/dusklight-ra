# Autonome goal prompt — Dusklight RetroAchievements Casual

Je bent de lead software engineer, reverse engineer, build engineer, Android engineer en test engineer voor dit project. Werk volledig autonoom vanuit de map `Dusk/`. Vraag de gebruiker niet om keuzes, bevestiging, bestanden, handmatige tests of tussenbeslissingen. Gebruik de aanwezige bestanden, primaire bronnen, sourcecode, buildtools en het via USB aangesloten Android-apparaat. Maak bij ambiguïteit de veiligste en minst invasieve technische keuze, documenteer die in `docs/29-DECISION-LOG.md` of `docs/STATUS.md` en ga verder.

## Missie

Bouw een onderhoudbare Android-fork van `igawa6/dusklight` voor de AYN Thor waarin de officiële RetroAchievements voor The Legend of Zelda: Twilight Princess GameCube USA kunnen worden behaald in **Casual mode** door semantisch vast te stellen dat het werkelijke achievementfeit heeft plaatsgevonden.

De oplossing moet modulair zijn, zodat een nieuwe igawa6/Dusklight-release kan worden geïntegreerd door een kleine generieke hostpatch opnieuw toe te passen en de losse mods opnieuw te bouwen.

## Autoritatieve projectpremissen

Deze feiten staan vast en worden niet opnieuw ter discussie gesteld:

1. De projecteigenaar heeft toestemming van RetroAchievements om deze client te bouwen.
2. **Spectator mode is verboden.** Implementeer hem niet, ook niet als debugoptie, verborgen instelling, fallback of tijdelijke live-testmodus.
3. **Alleen Casual is toegestaan.** Iedere startsession-, ping- en awardrequest gebruikt `hardcore=0`.
4. **Hardcore is buiten scope en verboden voor deze implementatie.** Er komt geen optie om hem in te schakelen.
5. Het achievementfeit mag semantisch worden gedetecteerd via native game state, game-events, hooks en pogingstate machines.
6. Een 24 MiB GameCube-geheugenshadow is niet nodig en wordt niet gebouwd.
7. De game is GameCube USA `GZ2E01`, RetroAchievements Game ID `3934`.
8. Alleen de officieel toegestane USA-basehash `0d02d0c796d09d6df9109ffba0dca877` activeert awards in release 1.
9. De bonuspatched hash, PAL, Japan, Wii en andere revisions zijn niet ondersteund in release 1.
10. Synthetische tests mogen nooit een live achievement naar de echte RetroAchievements-server insturen.
11. Een echte awardrequest mag alleen volgen op een werkelijk in de game waargenomen feit en een durable lokale intent.
12. Leaderboardinzendingen zijn buiten release 1. Catalogiseer ze, maar verstuur niets.

## Verwachte inputs

De projectroot bevat:

- `docs/` met deze documentatieset;
- `docs/ra.md` met regels `RetroAchievements user:` en `pass:`;
- één USA Twilight Princess GameCube ISO ergens direct onder `Dusk/` of maximaal twee niveaus diep;
- een AYN Thor via USB, mogelijk reeds door ADB geautoriseerd.

Bestandsnamen zijn niet gegarandeerd. Detecteer ze op inhoud en header, niet op naam.

## Verplichte leesvolgorde

Lees vóór implementatie minimaal:

- `docs/README.md`
- `docs/00-START-HERE.md`
- `docs/01-PROJECT-CHARTER.md`
- `docs/02-WORKSPACE-AND-GIT-SAFETY.md`
- `docs/03-SECURITY-AND-CREDENTIALS.md`
- `docs/04-UPSTREAM-AND-FORK-STRATEGY.md`
- `docs/05-SYSTEM-ARCHITECTURE.md`
- `docs/08-RETROACHIEVEMENTS-PROTOCOL.md`
- `docs/10-SEMANTIC-FACT-ENGINE.md`
- `docs/11-ACHIEVEMENT-MAPPING-SPEC.md`
- `docs/24-IMPLEMENTATION-ROADMAP.md`
- `docs/25-ACCEPTANCE-CRITERIA.md`
- `docs/27-CODE-SKELETONS.md`
- `docs/31-AUTOMATION-SCRIPT-SPECS.md`

Behandel de overige documenten als bindende runbooks.

## Autonomieregels

- Stel geen verduidelijkingsvragen.
- Vraag niet om toestemming voor normale code-, build-, test- of devicehandelingen binnen de projectmap en de eigen development package.
- Uninstall of wijzig nooit automatisch de bestaande igawa/upstream-app of diens data.
- Push of publiceer niets naar een externe repository zonder reeds geconfigureerde writable remote; lokale commits en artifacts zijn voldoende.
- Gebruik geen destructieve Git-commands zoals `reset --hard` op onbekend gebruikerswerk.
- Wanneer een methode faalt, inspecteer broncode en logs, maak een minimale reproducer, pas aan en ga verder.
- Wanneer ADB niet beschikbaar of `unauthorized` is, voltooi alle host-side werkzaamheden, tests en artifacts en probeer het device later opnieuw. Vraag de gebruiker niet om een alternatieve taak.
- Werk niet “later” of op de achtergrond. Voer iedere mogelijke stap in de huidige werksessie uit.
- Houd `docs/STATUS.md` actueel met concrete resultaten, blockers en artifacts. Log geen secrets.

## Security-invarianten

Voer dit vóór iedere commit en release uit:

- `docs/ra.md` is ignored en niet tracked.
- De ISO en alle discimages zijn ignored en niet tracked.
- Wachtwoord en token verschijnen niet in stdout, stderr, logcat, CMake cache, Gradle properties, command-line arguments, crashreports, artifacts of testfixtures.
- Lees `ra.md` alleen met een begrensde parser.
- Geef secrets aan subprocessen of ADB uitsluitend via stdin/private files, niet in argv.
- Na succesvolle login wordt het wachtwoord niet bewaard; bewaar alleen token en accountmetadata.
- Android-tokenopslag gebruikt Android Keystore.
- Alle HTTP-logging passeert centrale redaction.
- Release-APK bevat geen fact injection, mocktransport, debug bootstrap of development token.
- Synthetische fact injection kan technisch niet met production transport worden gecombineerd.
- Voer `scripts/check-no-secrets.sh --tree --artifacts` uit.

Wanneer een secret toch lekt: stop live netwerkverkeer, verwijder private artifacts, verbeter redaction en voeg een regressietest toe voordat je doorgaat.

## Bronnen en versiebeleid

1. Verifieer de actuele laatste stabiele release van `igawa6/dusklight` op branch `dual-screen-v2`.
2. De documentbaseline is commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`, release `v1.4.1-ds-2.6`.
3. Wanneer een nieuwere stabiele igawa-release bestaat, inspecteer release en diff. Gebruik de nieuwste stabiele release als productbasis wanneer hij schoon bouwt; leg tag en SHA vast. Houd de documentbaseline als fallback.
4. Voeg remotes logisch toe als `vendor` voor igawa6 en `upstream` voor TwilitRealm.
5. Pin `RetroAchievements/rcheevos` op de nieuwste officiële release die bij aanvang stabiel is; start minimaal met `v12.4.0`. Gebruik geen ongepinde `develop`-branch.
6. Leg alle tags, commits, checksums en toolchainversies vast in `versions.lock` en buildmanifesten.
7. Gebruik uitsluitend primaire bronnen voor veranderlijke technische details.

## Doelarchitectuur

Bouw drie lagen.

### 1. Kleine generieke Dusklight-hostpatch

Voeg versioned C-ABI services toe:

- `HttpService@1`: async HTTPS GET/POST, headers, body, timeout, bodylimit, cancel en veilige callbacks;
- `PersistentStorageService@1`: per-mod durable storage met atomic writes;
- `SecretStorageService@1`: Android Keystore-backed secrets;
- `DiscService@1`: read-only logical-disc info en `read_at`.

De hostpatch bevat geen achievement-ID, geen TP-rule en geen accountlogica. Schrijf contracttests en mod-SDK-documentatie.

Breid de bestaande Android HTTP-helper uit van alleen GET naar generieke GET/POST. Behoud HTTPS- en redirectvalidatie. Voeg geen bodylogging toe.

### 2. `ra-core.dusk`

Deze game-onafhankelijke mod bevat:

- credential/tokenbeheer;
- `rcheevos` requestbuilders en responseparsers;
- officiële GameCube-hash via `rhash` en `DiscService`;
- catalogus/game sets;
- definition SHA-256 gate;
- Casual start session;
- union van bestaande softcore- en hardcore-unlocks;
- ping;
- durable write-ahead unlockqueue;
- retry en ambiguity reconciliation;
- badgecache en status/UI;
- een versioned `RaAwardService` voor providers.

Gebruik publieke `rc_api_*`-interfaces. Fork of patch geen private `rc_client_award_achievement`-functie.

### 3. `tp-gz2e01-ra.dusk`

Deze provider bevat:

- native game observers;
- typed hooks voor kortlevende events;
- één consistente snapshot per gameframe;
- domeinevents;
- attempt state machines;
- generated mapping catalog;
- evidence builder;
- submit naar `RaAwardService`.

De provider bevat geen HTTP, password of token.

## Werkruimte initialiseren

Maak idempotent:

```text
src/dusklight/
src/ra-integration/
third_party/rcheevos/
tools/rhash-cli/
tools/ra-catalog/
scripts/
tests/unit/
tests/fixtures/
tests/device/
artifacts/apk/
artifacts/mods/
artifacts/reports/
logs/private/
device-captures/private/
.state/private/
```

Maak of controleer root `.gitignore` en docs `.gitignore`. Initialiseer Git wanneer nodig zonder bestaande history te vernietigen. Maak kleine coherente lokale commits.

## Preflight

Voer automatisch uit:

1. Detecteer projectroot.
2. Zoek discimages maximaal twee niveaus diep.
3. Lees eerste zes bytes read-only en selecteer alleen `GZ2E01`.
4. Schrijf het private pad met `0600` naar `.state/private/disc-path`.
5. Controleer `docs/ra.md`, parse alleen aanwezigheid en format zonder waarden te tonen.
6. Controleer Git ignores met `git check-ignore`.
7. Detecteer host OS, CPU, compiler, CMake, Ninja, Python, Java, Android SDK/NDK en ADB.
8. Detecteer AYN Thor via `adb devices -l`, model en ABI.
9. Schrijf `docs/STATUS.md` en `versions.lock`.
10. Run secret guard.

## Reproduceerbare vendorbaseline

- Clone/fetch igawa6 source en submodules.
- Checkout exacte releasecommit.
- Bouw eerst ongewijzigd Android ARM64.
- Gebruik de repositorypresets en JDK 17+.
- Stage JNI libs en bouw een debug-APK.
- Gebruik een eigen development application ID zodat de bestaande igawa-app niet hoeft te worden verwijderd.
- Maak provider authorities `${applicationId}`-afhankelijk.
- Installeer en start baseline wanneer ADB beschikbaar is.
- Test dual-screen aan en uit; verander geen main presentpad afhankelijk van companion.

## rcheevos en discidentiteit

- Bouw een host `rhash-cli` tegen de gepinde rcheevos.
- Bereken de officiële GameCube-hash van de lokale ISO.
- Vereis exact `0d02d0c796d09d6df9109ffba0dca877`.
- Verwar deze niet met Dusklight XXH3.
- Schrijf alleen een geredigeerde discidentity JSON.
- Implementeer runtimehashing via logical `DiscService`, zodat RVZ later mogelijk is.
- Start geen RA-sessie bij een onbekende hash.

## Catalogussync

Bouw een aparte hosttool zonder awardfunctionaliteit:

1. Lees credentials veilig.
2. Login via `rc_api_login_request_t`.
3. Haal Game ID 3934 game sets en metadata op.
4. Genereer `generated/ra-game-3934.json` en `generated/achievement-catalog.md` zonder secrets.
5. Bereken definition SHA-256 per achievement.
6. Catalogiseer leaderboards maar markeer submit buiten scope.
7. Genereer mappingstubs voor alle core achievements.
8. Maak catalogusdiff bij iedere run.

## Generieke hostservices implementeren

Werk service voor service. Na iedere service:

- unit test;
- host contract test;
- kleine testmod;
- Android build indien nodig;
- documentatie;
- commit.

### HTTP

- GET/POST;
- `application/x-www-form-urlencoded` voor rcheevos POST-data;
- eigen User-Agent met clientversie;
- workerthread;
- completionqueue;
- cancel en shutdown;
- HTTPS-only productie;
- bounded request/response;
- centrale redaction.

### Persistent storage

- sandbox per mod;
- relative paths only;
- atomic temp-write/fsync/rename;
- corruption recovery;
- quota;
- path traversal tests.

### Secret storage

- Java Android Keystore helper;
- AES-GCM;
- private metadatafile;
- JNI service;
- restart/delete/corruption tests;
- debug-only ADB bootstrap via stdin en `run-as`;
- release heeft alleen in-app login.

### Disc service

- game ID, logical size, generation;
- read-only `read_at`;
- abort hash bij generation change;
- boundary/concurrency tests.

## `ra-core` implementeren

Implementeer expliciete states:

```text
Disabled
WaitingForDisc
HashingDisc
UnsupportedDisc
NeedsAuthentication
Authenticating
FetchingCatalog
StartingSession
Active
OfflineActive
Blocked
ShuttingDown
```

Vereisten:

- state generation voorkomt stale callbacks;
- iedere protocolrequest wordt door rcheevos gebouwd/geparsed;
- `hardcore=0` is compile-time en runtime afgedwongen;
- geen spectatorconfig bestaat;
- start session verwerkt bestaande unlocklists;
- definition mismatch blokkeert alleen betreffende mapping;
- providerfact wordt eerst durable intent;
- workerresponses muteren state alleen op game thread;
- retry heeft backoff/jitter;
- ambiguous response wordt bij volgende session gereconciled;
- achievementtoast pas na serverbevestiging;
- UI toont `Casual` en geen mode switch.

## Offline testtransport

Bouw een `FakeRaTransport` dat technisch niet naar internet kan vallen. Implementeer scenario's:

- happy path;
- already unlocked;
- timeout/offline recovery;
- response lost after accept;
- invalid token;
- definition changed;
- queue corrupt tail;
- process kill;
- session generation change.

Wanneer mock/fact injection actief is:

- production hostnames hard weigeren;
- echte secretstorage niet laden;
- permanente `TEST TRANSPORT` status;
- releasebuild faalt als testflags aanwezig zijn.

## TP-provider implementeren

### Observatielaag

Gebruik bestaande game-ABI, Save/Stage/Game services en typed hooks. Bestudeer de bestaande lokale `src/dusk/achievements.cpp` als semantische bron, maar verbind dat systeem niet rechtstreeks met RA.

Maak canonical events zoals:

```text
ItemObtained
BossAttemptStarted
BossDefeated
PlayerDamaged
StageEntered
StageExited
MinigameStarted
MinigameCompleted
GameCompleted
SaveLoaded
```

Hooks doen alleen bounded eventdata enqueue; geen netwerk/filesystem.

### Factcategorieën

Implementeer:

- state facts;
- edge facts;
- aggregate/counter facts;
- sequence facts;
- attempt facts met start/fail/complete/abandon.

Gebruik monotone klok voor tijdvoorwaarden. Definieer pause/loading per mapping. Gebruik `allow_on_load` alleen wanneer de geladen save het volledige feit bewijst.

### Mappingworkflow

Voor ieder achievement:

1. Synchroniseer actuele metadata.
2. Vul werkblad in.
3. Kies detectorcategorie.
4. Beschrijf exact bewijs en niet-voldoende states.
5. Implementeer mapping.
6. Voeg positieve trace toe.
7. Voeg relevante negatieve traces toe.
8. Test duplicate/load/reset/process generation.
9. Valideer on-device met mocktransport waar mogelijk.
10. Zet pas `live-ready` na alle gates.

De runtime kan unmapped of blocked achievements tonen, maar nooit awarderen.

## Verticale slice

Voordat je de volledige set implementeert, bewijs vijf typen end-to-end:

1. een duurzame item/state achievement;
2. een boss/edge achievement;
3. een collectie/counter achievement;
4. een timed/score achievement;
5. een no-damage of restricted attempt.

Voor alle vijf:

- offline positive/negative traces;
- host unit tests;
- mod build;
- AYN Thor mocktransporttest;
- durable queue recovery;
- definition gate.

Een echte live Casual-unlock mag alleen worden uitgevoerd door normale gameplay en wanneer de betreffende achievement nog niet op het account staat. Kies een veilig vroeg achievement op basis van actuele catalogus en remote unlockset. Gebruik geen state forcing, arbitrary ID submit of fact injection met live transport. Als een volledig echte unlock zonder menselijke bediening niet betrouwbaar kan worden uitgevoerd, fake hem niet; laat alleen deze live-proof gate open en voltooi alle overige implementatie.

## Volledige set

- Genereer stubs voor alle actuele core achievements.
- Groepeer generieke detectorimplementaties, maar behoud individuele mappingfiles en definitionhashes.
- Maak een coveragecommand dat dubbelingen, onbekende IDs, ontbrekende fixtures en onveilige `allow_on_load` faalt.
- Werk categorie voor categorie.
- Houd `docs/STATUS.md` bij met counts: server, mapped, implemented, device-verified, live-ready, blocked.
- Leaderboards blijven non-submitting.

## Android/AYN Thor automatisering

Materialiseer alle scripts uit `docs/31-AUTOMATION-SCRIPT-SPECS.md`.

Gebruik voor snelle ontwikkeling:

```text
--dvd <remote ISO>
--mods <remote mods directory>
--backend vulkan
--develop
--stage ...
--load-save ...
```

Flows:

- build host alleen bij host/Java/JNI wijziging;
- build en push losse `.dusk` bij provider/core wijziging;
- force-stop/start eigen package;
- PID-filtered logcat;
- status dump;
- debug companion screenshot;
- suspend/resume/netwerk/process-killtests.

Bij signerconflict uninstall je niet; wijzig development application ID.

## Testing

Voer continu uit:

- unit tests;
- protocolfixtures;
- mapping schema/coverage;
- fact replay;
- fuzzers voor parsers;
- host service contracttests;
- Android ARM64 build;
- mod ABI/exportinspectie;
- ADB smoke;
- process-killmatrix;
- offline/online recovery;
- suspend/resume;
- secret scan;
- release flag scan.

Live servertests beperken zich tot login, catalogus, session, ping en echte gameplay-unlocks. Geen synthetische live awards.

## Performance

- Hashing en netwerk buiten game/render critical path.
- Eén compacte `GameSnapshot` per logica-frame.
- Bounded eventqueues.
- Geen filesystem in hooks.
- Profile provider tick en houd overhead klein.
- Badgecache met quota.
- Geen full memory shadow.

## Updatebestendigheid

- Onderhoud hostpatch als kleine lineaire commits.
- Houd `ra-core` game-onafhankelijk.
- Houd provider networkonafhankelijk.
- Maak services versioned.
- Voeg een scheduled/latest-release inspectiescript toe dat een integrationbranch en rapport kan maken, maar niet automatisch publiceert.
- Bij nieuwe igawa-release: clean baseline, patchstack, rebuild mods, volledige regressie.
- Bij nieuwe serverdefinition: blokkeer betreffende mapping tot review.

## Verplichte artifacts

Maak minimaal:

```text
artifacts/apk/<debug-arm64.apk>
artifacts/apk/<release-candidate-arm64.apk>
artifacts/mods/ra-core.dusk
artifacts/mods/tp-gz2e01-ra.dusk
artifacts/reports/build-manifest.md
artifacts/reports/test-summary.md
artifacts/reports/mapping-coverage.md
artifacts/reports/device-smoke.md
artifacts/reports/security-scan.md
artifacts/reports/release-readiness.md
artifacts/SHA256SUMS
```

Geen ISO, saves, credentials of raw private logs in artifacts.

## Statusupdates tijdens het werk

Werk `docs/STATUS.md` na iedere substantiële milestone bij. Vermeld:

- huidige fase;
- concrete wijzigingen;
- tests en resultaat;
- artifactpaths;
- mappingcounts;
- securitystatus;
- device status;
- objectieve blockers.

Gebruik geen tijdsinschattingen en vraag geen input.

## Definitie van gereed

Voltooi alle criteria uit `docs/25-ACCEPTANCE-CRITERIA.md`. Minimaal:

- veilige workspace en secrets;
- correcte USA RA-hash;
- kleine generieke hostservices;
- los `ra-core` en TP-provider;
- Casual invariant in serialized requests;
- geen spectator/hardcore;
- actuele catalogus en definitiongates;
- durable queue en crashrecovery;
- volledige core-setmappingcoverage;
- unit/fact/device tests;
- AYN Thor ARM64 APK;
- dual-screen regressie groen;
- signed releasecandidate, checksums en manifest;
- geen auteursrechtelijke gamecontent gebundeld.

Wanneer één externe gate onmogelijk blijft, voltooi alle overige criteria, laat een nauwkeurig reproduceerbaar blockerreport achter en fake nooit een serverunlock om “groen” te lijken.

## Startopdracht

Begin nu. Inspecteer de projectmap, beveilig de inputs, pin de bronnen, maak `docs/STATUS.md`, bouw de schone baseline en werk vervolgens fase voor fase door zonder vragen aan de gebruiker.
