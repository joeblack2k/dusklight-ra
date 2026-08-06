# Implementatieroadmap

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Werkwijze

De agent werkt fase voor fase. Iedere fase eindigt met code, tests, artifacts en een statusupdate. Hij vraagt niet om voorkeuren; bij meerdere redelijke opties kiest hij de minst invasieve en documenteert hij de beslissing.

## Fase 0 — veilige werkruimte

Deliverables:

- Gitignore en secret guard;
- lokale ISO-detectie;
- `ra.md` parsertests met placeholders;
- versions.lock;
- toolchaininventaris;
- ADB-inventaris;
- STATUS.md.

Gate:

- ISO en `ra.md` worden door Git genegeerd;
- geen secret in logs;
- baselinebronnen gepind.

## Fase 1 — reproduceerbare baseline

Deliverables:

- vendorclone;
- ongewijzigde Android ARM64-build;
- debug package-ID die naast igawa kan bestaan;
- install/launchscript;
- template-mod op device.

Gate:

- app start met lokale ISO;
- mod logt initialize/update/shutdown;
- dual-screen baseline niet beschadigd.

## Fase 2 — rcheevos en catalog tooling

Deliverables:

- gepinde `rcheevos`;
- `rhash-cli`;
- officiële hashvalidatie;
- credentialparser;
- host-side catalog sync;
- gegenereerde catalogus zonder secrets.

Gate:

- hash exact toegestaan;
- Game ID 3934 metadata opgehaald;
- aantal achievements dynamisch vastgelegd;
- geen awardrequestmogelijkheid in tool.

## Fase 3 — generieke hostservices

Deliverables:

- HTTP GET/POST service;
- persistent storage;
- Android secret storage;
- disc service;
- servicecontracttests;
- mod SDK docs.

Gate:

- testmod gebruikt iedere service;
- bodyredactie bewezen;
- atomic write/recovery bewezen;
- Keystore survives restart;
- logical disc reads correct.

## Fase 4 — ra-core zonder live award

Deliverables:

- account/session/catalog state machine;
- Casual invariant;
- remote unlock reconciliation;
- queue;
- fake transport;
- UI/status;
- ping.

Gate:

- mocksuite volledig groen;
- live login/catalog/startsession/ping werkt;
- geen codepad kan synthetisch een live award starten.

## Fase 5 — provider verticale slice

Implementeer vijf representatieve achievements:

1. duurzame item/state achievement;
2. eenmalig boss/event achievement;
3. collectie/counter achievement;
4. timed of score achievement;
5. no-damage/restricted attempt achievement.

Gate:

- positieve/negatieve traces;
- on-device facts;
- queue/crash recovery;
- eerste echte live Casual-unlock alleen door normale gameplay.

## Fase 6 — volledige core-setmapping

Werk catalogus systematisch af. Groepeer vergelijkbare regels, maar behoud per-achievement mappings en tests.

Gate:

- 100% cataloguscoverage;
- iedere mapping minimaal analyzed;
- alleen live-ready awards actief;
- geen stil unmapped unlockpad.

## Fase 7 — hardening

Deliverables:

- fuzzing;
- process-killmatrix;
- suspend/resume;
- offline recovery;
- definition-change drills;
- performanceprofiling;
- secret scan en release stripping.

## Fase 8 — releasecandidate

Deliverables:

- stable package ID;
- signed APK;
- bundled mods;
- buildmanifest/checksums/licenses;
- update/migrationtest;
- volledige acceptance report.

## Continue taken

Na iedere fase:

- update `docs/STATUS.md`;
- update decision log;
- run secret scan;
- commit kleine coherente wijzigingen;
- behoud groen baselinetestresultaat;
- genereer geen gebruikersvragen.
