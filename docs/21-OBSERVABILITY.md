# Observability, logging en diagnose

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Doel

Problemen moeten zonder debugger en zonder gevoelige data reproduceerbaar zijn. Observability is verdeeld in structured logs, status snapshots, counters en optionele debugcaptures.

## Logcategorieën

Gebruik vaste categorieën:

```text
ra.account
ra.catalog
ra.session
ra.transport
ra.queue
ra.award
ra.badge
ra.provider.tp
ra.fact
ra.attempt
ra.security
ra.device
```

Iedere logregel bevat:

- severity;
- monotone timestamp;
- session generation;
- componentversion;
- eventcode;
- relevante niet-geheime IDs.

## Verboden logging

Nooit loggen:

- password;
- API-token;
- volledige request URL of body wanneer credentials zijn opgenomen;
- Authorization-header;
- inhoud van `ra.md`;
- bootstrapbestand;
- ISO-content;
- volledige save;
- raw memory;
- Android keystoreblob.

## Requestlog

Voorbeeld:

```json
{
  "category": "ra.transport",
  "event": "request_complete",
  "operation": "award_achievement",
  "achievement_id": 12345,
  "http_status": 200,
  "duration_ms": 284,
  "response_bytes": 317,
  "attempt": 1
}
```

## Status snapshot

Implementeer een lokaal statusdocument dat via UI en debugcommand kan worden opgevraagd:

```json
{
  "schema": 1,
  "client_version": "...",
  "host_build_id": "...",
  "mode": "casual",
  "test_transport": false,
  "disc": {
    "game_id": "GZ2E01",
    "ra_hash": "0d02...",
    "supported": true
  },
  "account": {
    "authenticated": true,
    "display_name": "<redacted-or-name>"
  },
  "session": {
    "state": "Active",
    "generation": 4,
    "last_ping_age_ms": 21000
  },
  "catalog": {
    "server_achievements": 149,
    "mapped": 149,
    "live_ready": 140,
    "blocked": 9
  },
  "queue": {
    "pending": 0,
    "ambiguous": 0,
    "permanent_errors": 0
  }
}
```

De snapshot bevat geen token.

## Counters

Houd bij:

- HTTP requests per operation/resultclass;
- retry count;
- catalogusrefreshes;
- definitions changed;
- facts emitted/ignored/deduplicated;
- intents created/confirmed/recovered;
- provider events dropped wegens queuefull;
- attempts started/completed/failed/abandoned;
- shutdown cancellations.

Counters worden lokaal geresetbaar gemaakt en niet automatisch extern geüpload.

## Event ringbuffer

Debugbuild bewaart de laatste 128 genormaliseerde provider-events en 64 state transitions. Geen pointerwaarden of raw structs. Deze ringbuffer kan bij een mislukte mappingtest naar JSON worden geëxporteerd.

## ADB-integratie

`collect-device.sh` maakt een timestamped map met:

```text
app-version.txt
package.txt
logcat.txt
status.json
display.txt
activity.txt
mod-list.txt
screenshot.png       # optioneel
report.md
```

Voer daarna automatisch redaction en secret scan uit. Alleen de geredigeerde map mag naar `artifacts/reports`.

## Crash breadcrumbs

Breadcrumbs bevatten alleen eventcodes en IDs. Voorbeeld:

```text
RA_SESSION_ACTIVE generation=4
RA_FACT_ACCEPTED achievement=12345
RA_INTENT_DURABLE intent=<uuid-prefix>
RA_HTTP_BEGIN operation=award
```

Geen requestbody.
