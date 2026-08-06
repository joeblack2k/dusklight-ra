# Semantische fact engine

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Begrip “feit”

Een fact is een gecontroleerde bewering over een gebeurtenis of toestand in de game, onafhankelijk van RetroAchievements-transport. Voorbeeld:

```json
{
  "fact_id": "tp.item.master_sword.obtained",
  "occurred_at_unix_ms": 1785940000123,
  "sequence": 4182,
  "evidence": {
    "source": "item_get_hook",
    "item": "master_sword",
    "before_owned": false,
    "after_owned": true
  }
}
```

De mappinglaag koppelt één of meer facts en statepredicaten aan een achievement-ID.

## Facttypen

### State fact

Bewijs is een duurzame gametoestand, bijvoorbeeld itembezit of tellerwaarde. Een state fact mag na het laden van een save worden vastgesteld wanneer de achievementmapping `allow_on_load: true` heeft.

### Edge fact

Bewijs is een overgang: item ontvangen, boss finishing blow, minigame afgerond. De overgang moet via een hook of before/after snapshot worden waargenomen. Alleen de eindtoestand is niet altijd voldoende.

### Attempt fact

Bewijs wordt gedurende een afgebakende poging opgebouwd. Voorbeelden: no damage, tijdslimiet, verboden item niet gebruikt, drie-heart clear.

### Aggregate fact

Bewijs combineert meerdere duurzame voorwaarden of meerdere events. Voorbeeld: alle bugs, alle skills en alle portals.

## Attempt lifecycle

Iedere attempt heeft:

```text
attempt_id
kind
start_sequence
start_monotonic_ms
start_stage/room
baseline state
flags
counters
disqualifiers
completion condition
persistence policy
```

Transitions:

```text
Idle -> Armed -> Active -> Completed
                    \-> Failed
                    \-> Abandoned
```

Een `Completed` attempt produceert maximaal één fact. `Failed` en `Abandoned` produceren diagnostiek maar geen award.

## Damagebron

Voor no-damage-achievements is levensverlies alleen onvoldoende: tijdelijke invulnerability, armor of scripted schade kunnen afwijkend zijn. Kies per mapping de correcte bron:

- speler damage-handler;
- life before/after;
- hit reaction;
- specifieke actorcollision;
- uitgesloten scripted events.

Leg de keuze per achievement vast en test negatieve gevallen.

## Timing

Gebruik een monotone klok voor pogingduur. Gebruik geen wall clock voor performancevoorwaarden. Wall clock is alleen voor `occurred_at` en `seconds_since_unlock`. Pauzes, loading en app-background worden per mapping expliciet meegeteld of uitgesloten.

## Persistence

Pogingstate wordt alleen persistent als een app- of processrestart de echte gamepoging kan voortzetten. Wanneer de game zelf bij restart de poging beëindigt, wordt de lokale attempt ook afgewezen. Bewaar nooit een `valid` attempt zonder controle van save/session generation.

## Deduplicatie

Facts hebben een monotone sequence en een deterministische fingerprint:

```text
SHA-256(game_hash || provider_version || fact_id || canonical_evidence || attempt_id)
```

Dezelfde fingerprint wordt nooit tweemaal in een intent omgezet.

## State-evaluatiecyclus

Per gameframe:

1. verwerk hookevents in volgorde;
2. update attempts;
3. neem één consistente statesnapshot;
4. evalueer statepredicaten;
5. emit nieuwe facts;
6. stuur facts naar `ra-core`;
7. wis frame-local events.

## Geen achievement-ID in low-level hooks

Hooks produceren domeinevents zoals `BossDefeated{boss_id}`. De mappinglaag beslist welk achievement daarbij hoort. Dit voorkomt dat game-observatie en servercatalogus door elkaar lopen.
