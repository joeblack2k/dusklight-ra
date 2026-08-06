# Dusk RetroAchievements documentatieset

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

Deze map is de volledige technische opdracht voor een autonome implementatie van RetroAchievements in de Android/dual-screen-fork van Dusklight. De implementatie gebruikt semantische feitdetectie: de code stelt vast dat het feit achter een achievement werkelijk is gebeurd en verstuurt daarna een officiële Casual-unlock. Er wordt geen 24 MiB GameCube-geheugenruimte nagebouwd.

## Vaste projectpremissen

- De projecteigenaar heeft toestemming van RetroAchievements om deze client te bouwen.
- Alleen Casual is toegestaan.
- Spectator wordt niet geïmplementeerd, ook niet als debugoptie, fallback of verborgen configuratie.
- Hardcore wordt niet geïmplementeerd.
- De USA GameCube-disc is verplicht.
- De officiële RetroAchievements-gamehash wordt door `rcheevos/rhash` berekend.
- Synthetische tests mogen nooit naar de echte RetroAchievements-server awardrequests sturen.
- Een live awardrequest mag alleen volgen op een werkelijk in de game waargenomen feit.
- De hostfork blijft klein en generiek; Twilight Princess-regels horen in een losse provider-mod.

## Verwachte lokale map

```text
Dusk/
├── <Twilight Princess USA GameCube ISO>
├── .gitignore
├── docs/
│   ├── ra.md                    # lokaal, nooit committen
│   ├── 90-GOAL-PROMPT.md
│   └── deze documentatieset
├── src/                         # wordt door de agent gemaakt
├── third_party/                 # wordt door de agent gemaakt
├── tools/                       # wordt door de agent gemaakt
├── scripts/                     # wordt door de agent gemaakt
├── tests/                       # wordt door de agent gemaakt
├── artifacts/                   # APK's, mods en testrapporten
└── device-captures/             # ADB-output en screenshots
```

## Leesvolgorde

1. `00-START-HERE.md`
2. `01-PROJECT-CHARTER.md`
3. `02-WORKSPACE-AND-GIT-SAFETY.md`
4. `03-SECURITY-AND-CREDENTIALS.md`
5. `04-UPSTREAM-AND-FORK-STRATEGY.md`
6. `05-SYSTEM-ARCHITECTURE.md`
7. `08-RETROACHIEVEMENTS-PROTOCOL.md`
8. `10-SEMANTIC-FACT-ENGINE.md`
9. `24-IMPLEMENTATION-ROADMAP.md`
10. `25-ACCEPTANCE-CRITERIA.md`
11. `90-GOAL-PROMPT.md`

De overige documenten zijn naslagwerken en uitvoeringsrunbooks. `90-GOAL-PROMPT.md` is de tekst die aan de autonome coding agent wordt gegeven.

## Documenten

- `00-START-HERE.md`: eerste inspectie, mapdetectie en verplichte preflight.
- `01-PROJECT-CHARTER.md`: doel, scope, non-goals en ontwerpregels.
- `02-WORKSPACE-AND-GIT-SAFETY.md`: ISO-, secret- en repositoryveiligheid.
- `03-SECURITY-AND-CREDENTIALS.md`: verwerking van `ra.md`, tokenopslag en logredactie.
- `04-UPSTREAM-AND-FORK-STRATEGY.md`: remotes, branches, patchstack en updatebeleid.
- `05-SYSTEM-ARCHITECTURE.md`: host, `ra-core` en TP-provider.
- `06-DUSKLIGHT-CODEBASE-MAP.md`: relevante bronbestanden en call sites.
- `07-MOD-SDK-AND-ABI.md`: `.dusk`-bundels, service-ABI en Android native mods.
- `08-RETROACHIEVEMENTS-PROTOCOL.md`: login, metadata, sessie, ping en award.
- `09-GAME-HASH-AND-DISC-IDENTITY.md`: GZ2E01 en officiële RA-hash.
- `10-SEMANTIC-FACT-ENGINE.md`: state facts, edge facts, attempts en aggregaten.
- `11-ACHIEVEMENT-MAPPING-SPEC.md`: schema voor alle achievementmappings.
- `12-RA-CORE-DESIGN.md`: generieke RetroAchievements-mod.
- `13-TP-PROVIDER-DESIGN.md`: GameCube-USA-specifieke feitdetectie.
- `14-HOST-SERVICE-PATCHES.md`: minimale generieke Dusklight-wijzigingen.
- `15-ANDROID-BUILD.md`: SDK/NDK/JDK, CMake, Gradle en APK.
- `16-ADB-AYN-THOR.md`: device-inspectie, installatie, launch en capture.
- `17-FAST-DEVELOPMENT-LOOP.md`: snelle mod-only iteratie zonder APK-rebuild.
- `18-TEST-STRATEGY.md`: unit-, component-, host- en device-tests.
- `19-TEST-HARNESS-AND-MOCKS.md`: offline transport en fact replay.
- `20-OFFLINE-QUEUE.md`: write-ahead unlockqueue en idempotentie.
- `21-OBSERVABILITY.md`: logging, statusdump, metrics en privacy.
- `22-RELEASE-AND-SIGNING.md`: package ID, signing en releasebundel.
- `23-UPSTREAM-UPDATE-RUNBOOK.md`: nieuwe igawa-release integreren.
- `24-IMPLEMENTATION-ROADMAP.md`: autonome fasering en gates.
- `25-ACCEPTANCE-CRITERIA.md`: harde definitie van gereed.
- `26-TROUBLESHOOTING.md`: bekende build-, ADB-, mod- en RA-fouten.
- `27-CODE-SKELETONS.md`: concrete C/C++/Java/CMake-skeletten.
- `28-ACHIEVEMENT-WORKBOOK-TEMPLATE.md`: per-achievement werkblad.
- `29-DECISION-LOG.md`: vooraf genomen beslissingen en wijzigingsformat.
- `30-SOURCE-REFERENCES.md`: gepinde primaire bronnen.
- `31-AUTOMATION-SCRIPT-SPECS.md`: scripts die de agent moet materialiseren.
- `32-STATUS-AND-REPORTING-TEMPLATE.md`: voortgangs- en blockerformat.
- `33-RA-GAME-3934-BASELINE.md`: openbare Game ID 3934-baseline en detectorvoorbeelden.
- `90-GOAL-PROMPT.md`: autonome hoofdopdracht.
- `ra.template.md`: voorbeeld voor het lokale credentialbestand.
