# Achievementmapping-specificatie

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Doel

Dit document definieert het machineleesbare contract waarmee de volledige achievementset wordt geïmplementeerd. Iedere mapping is reviewbaar zonder de detectorcode te openen.

## Catalogussync

Maak `tools/ra-catalog` dat na login de actuele Game ID 3934-data ophaalt en twee niet-geheime bestanden schrijft:

```text
generated/ra-game-3934.json
generated/achievement-catalog.md
```

Per achievement bevat de JSON:

```json
{
  "achievement_id": 12345,
  "set_id": 3934,
  "set_type": "core",
  "title": "Server title",
  "description": "Server description",
  "points": 5,
  "achievement_type": "standard",
  "definition": "server condition string",
  "definition_sha256": "...",
  "server_updated": 1780000000,
  "badge_name": "...",
  "badge_url": "...",
  "badge_locked_url": "..."
}
```

De tool schrijft geen username, token, password, request URL met credentials of servercookie.

## Lokale mappingbestanden

Aanbevolen indeling:

```text
mappings/
├── progression.yaml
├── bosses.yaml
├── dungeons.yaml
├── items.yaml
├── collections.yaml
├── minigames.yaml
├── challenges.yaml
└── misc.yaml
```

## Mapping-schema

```yaml
schema: 1
achievement_id: 12345
expected_definition_sha256: "..."
detector_id: "tp.ganon.finishing_blow"
status: "implemented"
category: "edge"
allow_on_load: false
repeat_policy: "once-per-account"

activation:
  game_id: 3934
  game_hashes:
    - "0d02d0c796d09d6df9109ffba0dca877"

predicate:
  rule: "event"
  event: "player.ganon_finishing_blow"

attempt:
  kind: null
  starts_on: null
  fails_on: []
  completes_on: null
  persist: false

evidence:
  fields:
    - "stage"
    - "player_proc_id"
    - "boss_state"
  source: "hook+state-crosscheck"

validation:
  positive_traces:
    - "tests/fixtures/ganon-finish-positive.json"
  negative_traces:
    - "tests/fixtures/ganon-finish-wrong-proc.json"
  device_cases:
    - "manual/ganon-normal-save"

notes:
  - "Do not unlock from final save bit alone."
```

## Geldige statuswaarden

- `unmapped`: catalogusitem bestaat maar geen lokale analyse.
- `analyzed`: feit en bewijsbron zijn beschreven.
- `implemented`: detector bestaat maar nog niet volledig gevalideerd.
- `device-verified`: positieve en negatieve on-device-test voltooid.
- `live-ready`: alle gates geslaagd, award toegestaan.
- `blocked-definition-changed`: serverdefinition wijkt af.
- `blocked-ambiguous`: semantisch bewijs nog onvoldoende.
- `retired`: achievement niet meer in actieve set.

Alleen `live-ready` mag een productie-intent maken.

## Geldige detectorcategorieën

- `state`: duurzame toestand, eventueel op load.
- `edge`: eenmalige overgang.
- `attempt`: state machine met start/fail/complete.
- `aggregate`: verzameling voorwaarden.
- `counter`: huidige waarde of monotone cumulatieve waarde.
- `sequence`: gebeurtenissen in specifieke volgorde.

## `allow_on_load`

`true` is alleen toegestaan wanneer het achievementfeit volledig door de geladen save wordt bewezen en er geen relevante manier, volgorde of challengevoorwaarde ontbreekt.

Voorbeelden die vaak `true` kunnen zijn:

- bezit van permanent equipment;
- aantal Poes, bugs of heart containers;
- een voltooid dungeonflag wanneer de achievement alleen dungeon completion vraagt.

Voorbeelden die vrijwel altijd `false` zijn:

- boss zonder schade;
- binnen een tijdslimiet;
- finishing blow;
- minigamescore in de huidige poging;
- zonder een bepaald item te gebruiken.

## Evidence

Evidence is compact, canoniek JSON. Het bevat voldoende gegevens om een lokale beslissing te reconstrueren, maar geen geheime of auteursrechtelijke dump. Richtlijn: maximaal 8 KiB per intent.

Verboden evidence:

- raw memory dump;
- ISO-data;
- token of username;
- vrije spelerstekst;
- volledige savefile.

## Revisioncontrol

Een mappingrevision is:

```text
<provider-semver>:<definition-sha-prefix>:<detector-revision>
```

Voorbeeld:

```text
1.2.0:4ea8f195c332:3
```

Een wijziging in serverdefinition of detectorsemantiek maakt een nieuwe revision. Pending intents bewaren de revision waarmee het feit is vastgesteld.

## Coveragecommand

Maak:

```bash
scripts/check-mapping-coverage.sh
```

Het faalt wanneer:

- een core achievement geen mappingfile heeft;
- een live-ready mapping een verkeerde definitionhash heeft;
- een mapping verwijst naar een onbekend achievement-ID;
- een positieve of negatieve fixture ontbreekt;
- twee mappings hetzelfde achievement-ID claimen;
- een live-ready mapping geen evidencevelden beschrijft;
- `allow_on_load` bij een attempt- of edge-mapping staat zonder expliciete exception.
