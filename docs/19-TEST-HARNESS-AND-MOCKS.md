# Testharnas en mocks

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Ontwerpdoel

Alle 149 mappings moeten synthetisch testbaar zijn zonder een echte RA-award. Daarom zijn gameplayobservatie en transport volledig te vervangen in testbuilds.

## Fact replay

Formaat:

```json
{
  "schema": 1,
  "game_id": 3934,
  "game_hash": "0d02d0c796d09d6df9109ffba0dca877",
  "initial_state": {
    "stage": "D_MN01",
    "life": 15,
    "max_life": 15
  },
  "frames": [
    {
      "dt_ms": 33,
      "events": [{"type": "BossAttemptStarted", "boss": "diababa"}]
    },
    {
      "dt_ms": 33,
      "events": [{"type": "BossDefeated", "boss": "diababa"}]
    }
  ],
  "expect": {
    "facts": ["tp.boss.diababa.defeated"],
    "achievement_ids": [12345],
    "not_achievement_ids": [12346]
  }
}
```

De runner gebruikt dezelfde rule- en attemptcode als de mod, maar geen gamehooks.

## Fake transport

`FakeRaTransport` implementeert:

- login;
- fetch catalog;
- start session;
- ping;
- award;
- timeouts en errors;
- deterministic clock.

Hij registreert requests voor assertions. Hij accepteert alleen `mock://` of een geïnjecteerde interface; hij kan nooit per ongeluk naar internet vallen.

## Productiebarrière

Wanneer test/fact injection is ingeschakeld:

- production hostnames worden geweigerd;
- secretstorage wordt vervangen door ephemeral teststorage;
- de UI toont permanent `TEST TRANSPORT`;
- release build faalt als `RA_ENABLE_FACT_INJECTION` of `RA_ENABLE_MOCK_TRANSPORT` is gedefinieerd;
- artifactscanner zoekt op debugstrings en symbols.

## Device fact injection

Voor on-device UI en lifecycle kan een debugprovider een trace uit private appstorage lezen. Gebruik `run-as` of app-external teststorage zonder secrets. De debugprovider emit facts naar een fake RA-core. Geen echte token wordt geladen.

## Mock scenario's

Maak standaardscenario's:

- `happy-path`;
- `already-unlocked`;
- `offline-then-recover`;
- `response-lost-after-server-accept`;
- `definition-changed`;
- `invalid-token`;
- `catalog-subset-added`;
- `queue-corrupt-tail`;
- `process-kill-after-intent`;
- `disc-generation-changed`;
- `provider-reloaded`.

## Golden requesttests

Serializeer de door rcheevos gebouwde request naar een geredigeerde canonical representatie en vergelijk:

```json
{
  "operation": "award_achievement",
  "achievement_id": 12345,
  "hardcore": 0,
  "game_hash": "0d02d0c796d09d6df9109ffba0dca877",
  "has_username": true,
  "has_token": true,
  "seconds_since_unlock": 12
}
```

Token- en passwordwaarden worden vóór snapshot vervangen.

## Fuzzing

Fuzz:

- credentialparser;
- queue JSON/binary parser;
- evidence canonicalizer;
- catalogusparser rond rcheevos responseownership;
- HTTP-headerlimits;
- mapping YAML/JSON parser.

Een malformed input mag de mod niet laten crashen of een awardrequest produceren.
