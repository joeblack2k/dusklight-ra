# RetroAchievements-protocol

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Bibliotheekkeuze

Gebruik `RetroAchievements/rcheevos` op de officiële tag `v12.4.0` en pin tevens de commit. Gebruik de openbare `rc_api_*`-requestbuilders en responseparsers. `rcheevos` levert zelf geen HTTP-stack.

De normale `rc_client`-runtime is niet de kern van dit ontwerp, omdat de unlockbeslissing niet door GameCube-memory conditions wordt geëvalueerd. Het project gebruikt wel de openbare protocol- en hashcode van `rcheevos`.

## Requestflow

### Login

Requestbuilder:

```c
rc_api_init_login_request(...)
```

Input:

- username;
- password bij eerste login, of token bij volgende login.

Response:

- case-corrected username;
- API-token;
- display name;
- scores en avatarinformatie.

### Game- en setmetadata

Gebruik bij voorkeur `fetch_game_sets`, omdat het huidige protocol een base set en eventuele subsets kan modelleren. Voor de eerste release activeert alleen de core/base set van Game ID 3934.

Sla per achievement op:

- ID;
- set-ID en settype;
- title;
- description;
- points;
- type;
- badge name en URL's;
- serverdefinition;
- `updated` timestamp;
- SHA-256 van de serverdefinition.

Geen token of username komt in de gegenereerde catalogus.

### Start session

Vul in:

```text
game_id = 3934
game_hash = officiële GZ2E01 RA-hash
hardcore = 0
```

De response bevat bestaande softcore- en hardcore-unlocks. De client maakt de union. Een Hardcore-unlock is vanzelf ook voldoende om lokaal niet opnieuw in Casual in te dienen.

### Ping

Gebruik een periodieke ping met:

- game-ID;
- gamehash;
- `hardcore = 0`;
- lokale rich-presencebeschrijving wanneer betrouwbaar.

Volg de timing van de gepinde rcheevos-clientimplementatie of de actuele officiële richtlijn. Centraliseer de intervalconstante en test geen pingstorm na resume.

### Award achievement

Gebruik:

```c
rc_api_award_achievement_request_t
```

Vul in:

- username;
- token;
- achievement-ID;
- `hardcore = 0`;
- goedgekeurde gamehash;
- `seconds_since_unlock` op basis van de durable facttijd.

De request wordt alleen gebouwd voor een durable, gevalideerde intent.

## Casual-only invariant

Implementeer drie lagen:

1. compile-time constante `kHardcore = 0`;
2. requestvalidator die ieder niet-nul veld afwijst;
3. tests die alle serialized session-, ping- en awardrequests inspecteren.

Er bestaat geen spectatorflag in eigen configuratie. Als een dependency een spectator-API bevat, wordt deze niet aangeroepen en niet blootgesteld.

## Definitionrevision gate

Een lokale mapping is gekoppeld aan de SHA-256 van de officiële serverdefinition. Bij mismatch:

- blokkeer alleen die achievement;
- toon status `definition-changed`;
- schrijf oude en nieuwe hash, nooit credentials;
- genereer een review-item;
- verstuur geen award totdat de mapping opnieuw is gevalideerd.

## Serverfouten

Classificeer:

- permanent: invalid achievement, wrong game/hash, invalid credentials, malformed request;
- transient: timeout, connection reset, 5xx, rate limiting;
- ambiguous: request verzonden maar response verloren.

Bij ambiguïteit blijft de intent staan en wordt vóór retry opnieuw de remote unlockstatus opgehaald of een idempotente award geprobeerd. De responseverwerker bepaalt of “already awarded” als succes kan worden behandeld.

## Leaderboards

Leaderboards worden in de catalogus opgenomen maar niet in release 1 ingestuurd. Zij vereisen een afzonderlijke semantische start/cancel/submit-state machine en aanvullende validatie. Geen leaderboardscore mag via de gewone achievement-factservice worden verzonden.
