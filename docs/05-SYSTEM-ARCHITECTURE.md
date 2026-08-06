# Systeemarchitectuur

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Overzicht

```text
Twilight Princess native game state
        │
        ▼
tp-gz2e01-ra.dusk
  ├── state observers
  ├── event hooks
  ├── attempt state machines
  ├── mapping catalog
  └── evidence builder
        │  RaAwardService.submit_fact(...)
        ▼
ra-core.dusk
  ├── account/session state
  ├── metadata catalog
  ├── definition revision gate
  ├── remote unlock set
  ├── write-ahead intent queue
  ├── HTTP transport
  ├── retry scheduler
  └── UI/status/toasts
        │
        ▼
Generic Dusklight host services
  ├── HttpService
  ├── PersistentStorageService
  ├── SecretStorageService
  ├── DiscService
  ├── UiService / LogService
  └── Hook/Game/Save/Stage services
        │
        ▼
RetroAchievements server — Casual only
```

## Component 1: host

De host levert infrastructuur, niet beleid. Verantwoordelijkheden:

- asynchrone HTTPS GET/POST;
- callbacklevering op een veilige game-thread boundary;
- persistente per-modstorage;
- keystore-backed secretstorage op Android;
- read-only logical-disc access;
- bestaande modloader, hooks, logging en UI;
- optioneel een monotone klokservice als de bestaande hostclock niet stabiel genoeg is.

## Component 2: `ra-core.dusk`

De generieke mod:

- gebruikt `rcheevos` requestbuilders en responseparsers;
- kent Game ID en hash pas nadat een provider zich aanmeldt;
- hardcodet Casual in iedere sessie-, ping- en awardrequest;
- publiceert een versiegebonden `RaAwardService`;
- haalt metadata op en bewaart een veilige cache;
- houdt een union van serverunlocks bij;
- valideert mappingrevision tegen de actuele definitionhash;
- maakt eerst een durable intent en verstuurt daarna;
- verwijdert een intent pas na ondubbelzinnig succes;
- kan meerdere gameproviders ondersteunen, maar slechts één actieve game per proces.

## Component 3: `tp-gz2e01-ra.dusk`

De provider:

- activeert alleen voor `GZ2E01` met de goedgekeurde RA-hash;
- bevat geen HTTP-code of secrets;
- observeert permanente state;
- installeert hooks voor kortlevende gebeurtenissen;
- beheert pogingstate machines;
- produceert een gestructureerd bewijsrecord;
- vraagt bij `ra-core` of een achievement al unlocked of geblokkeerd is;
- verstuurt nooit rechtstreeks een HTTP-request.

## Servicegrens

Een factsubmit bevat minimaal:

```c
struct RaFactSubmission {
    uint32_t struct_size;
    uint32_t achievement_id;
    const char* detector_id;
    const char* mapping_revision;
    uint64_t occurred_at_unix_ms;
    uint64_t monotonic_sequence;
    const uint8_t* evidence_json;
    size_t evidence_size;
};
```

`ra-core` controleert:

- actieve sessie;
- juiste game;
- achievement bestaat in de actieve set;
- achievement is niet remote unlocked;
- mappingrevision komt overeen;
- testtransport is niet gekoppeld aan productiehost;
- geen bestaande pending intent voor dezelfde achievement;
- `hardcore` blijft nul.

## Threading

- Game-observers en hooks draaien op de game thread.
- Factsubmissions worden op die thread gekopieerd naar `ra-core`.
- HTTP draait op één of meer workers.
- Workerresponses worden gekopieerd naar een lockvrije of mutexbeveiligde completionqueue.
- Mutatie van session state, UI en modservices gebeurt alleen op de game thread.
- Shutdown annuleert workers en wacht gecontroleerd voordat code-unload plaatsvindt.

## Mod lifecycle

Bij `mod_initialize`:

- services importeren;
- schema's openen;
- cataloguscache lezen;
- callbacks registreren;
- geen live award versturen.

Bij `mod_update`:

- completions verwerken;
- retries plannen;
- pings plannen;
- statefacts evalueren;
- UI/status verversen.

Bij `mod_shutdown`:

- providers eerst stoppen;
- callbacks verwijderen;
- queue atomisch flushen;
- workers annuleren/joinen;
- secrets niet loggen;
- services vrijgeven.

## Waarom geen shadow RAM

Een native reimplementation heeft geen originele GameCube-processlayout. Het reconstrueren van 24 MiB geheugen voegt complexiteit toe zonder noodzakelijk bewijs te verbeteren. Semantische detectors lezen de daadwerkelijke native gamestatus en volgen gebeurtenissen die voor het achievementfeit relevant zijn.
