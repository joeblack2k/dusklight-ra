# Ontwerp van tp-gz2e01-ra.dusk

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Doel

De provider vertaalt native Twilight Princess-observaties naar semantische facts. Hij activeert uitsluitend voor GameCube USA en de goedgekeurde RA-hash.

## Bronindeling

```text
src/
├── mod.cpp
├── Provider.cpp/.hpp
├── GameSnapshot.cpp/.hpp
├── EventBus.cpp/.hpp
├── Evidence.cpp/.hpp
├── MappingRegistry.cpp/.hpp
├── observers/
│   ├── SaveObserver.cpp
│   ├── InventoryObserver.cpp
│   ├── StageObserver.cpp
│   ├── PlayerObserver.cpp
│   └── CounterObserver.cpp
├── hooks/
│   ├── ItemHooks.cpp
│   ├── BossHooks.cpp
│   ├── DamageHooks.cpp
│   ├── MinigameHooks.cpp
│   └── CompletionHooks.cpp
├── attempts/
│   ├── AttemptManager.cpp
│   ├── NoDamageAttempt.cpp
│   ├── TimedAttempt.cpp
│   └── RestrictedActionAttempt.cpp
└── rules/
    ├── StateRules.cpp
    ├── EdgeRules.cpp
    ├── AggregateRules.cpp
    └── CustomRules.cpp
```

## Bestaande semantische bronnen

De bestaande lokale achievementcode bewijst dat native toegang beschikbaar is tot onder meer:

- `dComIfGs_*` save- en inventarisfuncties;
- eventbits;
- collectables;
- Poes en bugs;
- hearts, wallet en equipment;
- stages en saved stagebits;
- speleractor en procedure-ID;
- bossactors;
- minigametimers en counters.

Hergebruik concepten, maar koppel de lokale achievementobjecten niet aan RetroAchievements.

## Snapshot

Maak één `GameSnapshot` per logica-frame met alleen gebruikte velden. Voorbeeld:

```cpp
struct GameSnapshot {
    uint64_t frame_sequence;
    bool play_scene_active;
    std::string stage;
    int room;
    int layer;
    int life;
    int max_life;
    int rupees;
    int poes;
    int bugs;
    uint64_t event_digest;
    InventorySnapshot inventory;
    PlayerSnapshot player;
};
```

State rules lezen uitsluitend dezelfde snapshot om inconsistenties binnen een frame te vermijden.

## Hooks

Gebruik de Dusklight HookService of typed hookhelpers. Een hook:

- doet zo weinig mogelijk;
- kopieert alleen primitive eventdata;
- roept geen netwerk of filesystem aan;
- mag geen exception laten ontsnappen;
- plaatst event in een bounded framequeue;
- wordt bij detach verwijderd.

## Eventnormalisatie

Low-level events worden domeinevents:

```text
Raw item ID -> ItemObtained{canonical_item}
Actor death -> BossDefeated{canonical_boss}
Damage callback -> PlayerDamaged{source, amount, scripted}
Stage transition -> StageExited/StageEntered
Meter result -> MinigameCompleted{kind, value, time_ms}
```

Canonical enums zijn stabiel en onafhankelijk van serverteksten.

## Statefacts op load

Na een save load wacht de provider tot:

- play scene actief is;
- save generation stabiel is;
- stage transition voltooid is;
- speleractor geldig is waar nodig.

Daarna evalueert hij mappings met `allow_on_load`. Een korte settleperiode voorkomt unlocks uit half geïnitialiseerde state.

## Attemptgrenzen

Start- en eindpunten worden per challenge gedefinieerd. Voorbeeld boss no damage:

```text
start: boss intro completed + player control actief
fail: relevante damage event, boss room verlaten, save reload, reset
complete: boss defeated event
abandon: process/session generation verandert
```

Bewaar baselines zoals life en itemuse. Gebruik expliciete disqualifierbits.

## Providerdiagnostiek

Expose lokaal:

- actieve stage en snapshot generation;
- laatste 64 domeinevents;
- actieve attempts en flags;
- laatst geëmite fact IDs;
- mappingstatus per achievement;
- hooks succesvol geïnstalleerd;
- provider build-ID.

Dit is alleen lokaal en redacteert vrije tekst.

## Releasegedrag

Debug-only functionaliteit zoals fact injection, event dump en forcing van stages wordt door compile-time flags uit de releasebibliotheek verwijderd. Een releaseprovider kan geen willekeurig achievement-ID aanroepen; hij kan alleen gecompileerde mappings evalueren.
