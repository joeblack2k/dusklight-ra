# Decision log

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Vooraf genomen beslissingen

### D-001 — Casual only

Status: definitief.

Spectator en Hardcore worden niet geïmplementeerd. Iedere relevante request heeft `hardcore=0`. Er komt geen mode switch.

### D-002 — Semantische feitdetectie

Status: definitief.

De client bewijst achievementfeiten via native toestand, events en attempts. Geen 24 MiB GameCube RAM-shadow.

### D-003 — Twee mods en minimale hostpatch

Status: definitief.

`ra-core.dusk` bevat protocol/session/queue. `tp-gz2e01-ra.dusk` bevat TP-regels. Host bevat alleen generieke services.

### D-004 — Alleen GameCube USA base hash

Status: definitief voor release 1.

`GZ2E01` plus officiële base hash. Geen PAL/Japan/Wii/bonuspatched hash.

### D-005 — Directe openbare rapi-aanroepen

Status: definitief uitgangspunt.

Gebruik publieke `rc_api_*` builders/parsers voor login, catalogus, session, ping en award. Fork geen private `rc_client_award_achievement`.

### D-006 — Geen synthetische live awards

Status: definitief.

Mocks en fact replay voor synthetische tests. Echte serveraward alleen na echte gameplay.

### D-007 — Definitionrevision gate

Status: definitief.

Mapping is alleen live bij overeenkomstige serverdefinitionhash.

### D-008 — Durable intent vóór transport

Status: definitief.

Een fact wordt eerst atomisch opgeslagen. Pas daarna kan een awardrequest worden gestart.

### D-009 — Eigen Android package-ID

Status: aanbevolen standaard.

Voorkomt signerconflict en destructieve uninstall van igawa-installatie.

### D-010 — Leaderboards uit release 1

Status: definitief scopebesluit.

Catalogiseren is toegestaan; submitten vereist later een afzonderlijk ontwerp.

## Format voor nieuwe beslissingen

```text
ID:
Titel:
Datum:
Status: proposed / accepted / superseded / rejected
Context:
Beslissing:
Alternatieven:
Gevolgen:
Tests/migratie:
Supersedes:
```

De agent voegt beslissingen toe wanneer een keuze architectuur, veiligheid, protocolsemantiek of updatecompatibiliteit beïnvloedt. Kleine implementatiedetails horen in commits, niet in dit log.
