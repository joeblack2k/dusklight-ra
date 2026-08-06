# Offline queue, crashherstel en idempotentie

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Kernregel

Een echt achievementfeit wordt eerst duurzaam geregistreerd en pas daarna naar RetroAchievements verstuurd.

## Intentstatussen

```text
Observed
Durable
Queued
InFlight
Confirmed
RejectedPermanent
BlockedDefinitionChanged
NeedsAuthentication
```

`Observed` bestaat alleen in memory. De provider krijgt pas `MOD_OK` nadat `Durable` is bereikt.

## Intentschema

```json
{
  "schema": 1,
  "queue_generation": 42,
  "game_id": 3934,
  "game_hash": "0d02d0c796d09d6df9109ffba0dca877",
  "intents": [
    {
      "intent_id": "uuid",
      "achievement_id": 12345,
      "fact_fingerprint": "sha256",
      "fact_time_unix_ms": 1785940000123,
      "mapping_revision": "1.0.0:abcdef123456:1",
      "evidence": {},
      "state": "Queued",
      "attempt_count": 0,
      "next_attempt_monotonic_hint_ms": 0,
      "last_error_class": null
    }
  ]
}
```

Username en token horen niet in de queue.

## Atomiciteit

Schrijf:

1. canonical data naar `queue.tmp`;
2. flush userspacebuffer;
3. fsync file wanneer service dit ondersteunt;
4. rename naar `queue.json`;
5. fsync directory waar beschikbaar.

Bewaar optioneel `queue.prev` voor herstel. Voeg checksum over canonical payload toe.

## Reconciliation bij start

1. Lees queue en herstel van vorige versie bij corruptie.
2. Start sessie.
3. Maak remote unlockunion.
4. Verwijder/markeer intents waarvan achievement remote unlocked is.
5. Controleer definitionrevision.
6. Plan resterende intents.
7. Verstuur in beperkte volgorde.

## Ambigue response

Wanneer de request mogelijk door de server is verwerkt maar de response ontbreekt:

- intent blijft bestaan;
- markeer `Ambiguous` intern of via errorclass;
- haal bij volgende sessie remote unlocks opnieuw op;
- als unlocked: `Confirmed`;
- anders: retry met dezelfde achievement en correcte `seconds_since_unlock`.

## Duplicate preventie

Blokkeer wanneer:

- achievement in remote union zit;
- achievement in confirmed local history zit;
- dezelfde achievement al pending is;
- dezelfde factfingerprint eerder is verwerkt;
- mappingstatus niet live-ready is.

## Process death

Test killpoints:

- vóór durable write;
- na tempwrite;
- na rename;
- na enqueue;
- tijdens HTTP-send;
- na serveraccept maar vóór local confirmation;
- tijdens queuecompaction.

Na iedere killpoint mag het resultaat alleen zijn: niet ingestuurd en opnieuw detecteerbaar, of exact eenmaal bevestigd. Nooit stil verlies en nooit meerdere gebruikerszichtbare unlocks.

## Retentie

Confirmed intents kunnen na een bewaartermijn worden gecompact, maar bewaar een kleine confirmed fingerprintindex om lokale duplicate events tijdens dezelfde account/gamecombinatie te onderdrukken. Evidence voor rejected intents blijft lokaal voor diagnose en kan via UI worden verwijderd.
