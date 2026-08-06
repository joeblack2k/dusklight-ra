# Acceptatiecriteria

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Projectgereed

Het project is pas gereed wanneer alle verplichte criteria aantoonbaar groen zijn.

## Veiligheid

- ISO is nooit tracked of in artifacts aanwezig.
- `docs/ra.md` is nooit tracked.
- Password is niet in logs, caches, argv, environment snapshots of APK aanwezig.
- Token is op Android Keystore-beschermd.
- Release-APK bevat geen mocktransport of fact injection.
- Secret scanner is groen.

## Disc en game

- Disc-ID is `GZ2E01`.
- Officiële RA-hash is exact `0d02d0c796d09d6df9109ffba0dca877`.
- Andere hash start geen RA-sessie.
- Game ID 3934 wordt gebruikt.
- Dusklight XXH3-hash wordt niet als RA-hash gebruikt.

## Modus

- Iedere startsessionrequest heeft `hardcore=0`.
- Iedere pingrequest heeft `hardcore=0`.
- Iedere awardrequest heeft `hardcore=0`.
- Er is geen Spectator UI, config, fallback of verborgen codepad.
- Er is geen Hardcore UI, config of codepad.
- Tests inspecteren serialized requests.

## Architectuur

- Hostpatch bevat geen TP-achievement-ID's.
- `ra-core` bevat geen TP-actor- of savekennis.
- TP-provider bevat geen password/token/HTTP.
- Service-ABI is versioned en contracttested.
- Mods kunnen apart worden herbouwd en gedeployed.

## Protocol

- Login en tokenlogin werken.
- Catalogus wordt actueel opgehaald en definitionhashes worden berekend.
- Start session verwerkt softcore én hardcore unlocks.
- Pings zijn rate-safe en resume-safe.
- Awardresponse wordt correct geparsed.
- Definitionwijziging blokkeert de mapping.

## Fact engine

- Iedere actieve achievementmapping heeft positieve en negatieve tests.
- `allow_on_load` is expliciet.
- Attemptmappings hebben start/fail/complete/abandon.
- Facts zijn deduplicated.
- Evidence is bounded en privacyveilig.
- Geen 24 MiB shadow RAM is vereist of aanwezig.

## Persistence

- Intent wordt vóór transport durable gemaakt.
- Processkill op alle kritieke punten verliest geen echt feit.
- Ambigue responses worden gereconciled.
- Duplicates worden onderdrukt.
- Queuecorruptie heeft herstelpad.

## Android/AYN Thor

- ARM64 APK bouwt en installeert.
- App kan naast igawa-installatie bestaan of update veilig over eigen vorige release.
- ISO en externe mods worden via ADB gevonden.
- Dual-screen en swap blijven werken.
- Suspend/resume en netwerkuitval veroorzaken geen dubbele requests.
- Debug screenshot/statuscapture werkt.
- Release bundled mods laden zonder `--mods`.

## Performance

- Provider voegt geen merkbare framestutter toe.
- State snapshot en mappingevaluatie blijven binnen afgesproken framebudget.
- Hashing en catalogusfetch gebeuren buiten kritieke render/gameplaypaden.
- Badgecache heeft quota.
- Eventqueues zijn bounded en dropgedrag is zichtbaar.

## Release

- APK is correct signed.
- VersionCode is monotone.
- SHA-256 en buildmanifest bestaan.
- Licenties zijn meegeleverd.
- Geen Nintendo-assets of ISO zijn gebundeld.
- Een echte Casual-unlock is minstens eenmaal end-to-end bewezen op AYN Thor door normale gameplay.
