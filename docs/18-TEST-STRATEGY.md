# Teststrategie

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Testpiramide

De meeste tests zijn offline en deterministisch. Live-accounttests zijn beperkt tot authenticatie, metadata, session/ping en echte gameplay-unlocks.

## Unit tests

Test minimaal:

- `ra.md` parser met placeholders;
- redaction;
- canonical JSON/evidencefingerprint;
- definitionhashgate;
- union van softcore/hardcore unlocks;
- Casual invariant;
- requestclassificatie GET/POST;
- retry backoff/jitter;
- queue atomicity en recovery;
- statefact edge suppression;
- attempt transitions;
- timestamp/seconds-since-unlock;
- cataloguscoverage.

## Componenttests

### Mock HTTP-service

Test requestcopy, cancel, completionthread, timeout en bodylimit.

### Persistent storage

Test atomic replace, crash tussen tempwrite en rename, quota, path traversal en corrupted files.

### Secret storage

Android instrumentation of JNI-test: put/get/delete, restart, wrong key/corrupt ciphertext en backup exclusion.

### Disc service

Test read boundaries, generation changes en concurrent hash abort. Gebruik een kleine synthetische file voor contracttests; de echte ISO alleen lokaal.

## Protocoltests

Gebruik opgeslagen, geredigeerde voorbeeldresponses of een lokaal mockprotocol. Test:

- succesvolle login;
- invalid token;
- catalogus met subset;
- definitionwijziging;
- start session unlocklists;
- successful award;
- already awarded;
- 5xx/timeout;
- malformed JSON;
- rate limit.

## Provider tests

Voor iedere mapping:

- positieve trace;
- minstens één relevante negatieve trace;
- duplicate/replay;
- loadgedrag;
- stage exit/reset;
- save reload;
- process/session generation change.

## Host build matrix

Minimaal:

- Linux of host desktop debug;
- Android ARM64 debug;
- Android ARM64 release;
- optioneel Android x86_64 voor emulator/CI.

## Device matrix

Verplicht op AYN Thor:

- cold start;
- single- en dual-screen aanwezig;
- screen swap aan/uit waar ondersteund;
- external mods directory;
- bundled mods in releasecandidate;
- Vulkan backend;
- suspend/resume;
- offline/online;
- force-stop/restart;
- datafolder custom/default indien gewijzigd.

## Live Casual tests

Toegestaan:

- login met echte credentials;
- catalogus ophalen;
- start session met `hardcore=0`;
- pings met `hardcore=0`;
- echte achievement behalen door normale gameplay;
- serverbevestiging en local reconciliation.

Verboden:

- fact injection met echte transport;
- willekeurig achievement-ID submitten;
- testachievement faken;
- spectator inschakelen;
- Hardcoreveld op 1 zetten;
- production token in CI.

## Regression corpus

Bewaar semantische traces, mappingfiles en geredigeerde protocolfixtures in Git. Bewaar ISO, saves en deviceprivate captures alleen lokaal. Documenteer voor handmatige cases hoe de lokale save wordt verkregen zonder hem te verspreiden.
