# Upstream- en forkstrategie

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Repositoryrollen

Gebruik drie logische bronnen:

- `vendor`: `igawa6/dusklight`, branch `dual-screen-v2` en diens releases;
- `upstream`: `TwilitRealm/dusklight`, canonical ontwikkeling;
- `ra`: onze kleine patchstack en eigen mods.

De productbasis is altijd een exacte igawa6-release of expliciet gepinde commit. Canonical upstream wordt alleen gebruikt voor vooruitlopende compatibiliteitstests en om generieke services waar mogelijk upstreambaar te ontwerpen.

## Baseline

De eerste baseline is:

```text
igawa6/dusklight
branch: dual-screen-v2
commit: 0e181e7f201cdad2430b4c9a974984ee95d3078f
release: v1.4.1-ds-2.6
```

Leg deze waarden vast in `versions.lock` en in ieder buildmanifest.

## Branches

Aanbevolen lokale branches:

```text
vendor/igawa-v1.4.1-ds-2.6
feature/host-services-v1
feature/ra-core-v1
feature/tp-gz2e01-provider-v1
integration/igawa-v1.4.1-ds-2.6-ra
release/<versie>
```

De hostpatch wordt als een korte, lineaire commitreeks onderhouden. Voorbeeld:

1. `mods: add generic async HTTP service`
2. `mods: add persistent storage service`
3. `android: add keystore-backed secret service`
4. `mods: add logical disc reader service`
5. `android: add RA development package configuration`
6. `tests: add host service contract tests`

Geen commit in deze reeks bevat een TP-achievement-ID.

## Nieuwe igawa-release

Bij een nieuwe release:

1. Fetch `vendor` en tags.
2. Controleer release-asset en commit.
3. Maak een nieuwe vendorbranch op de releasecommit.
4. Pas de hostcommitreeks toe met rebase of cherry-pick.
5. Los conflicten per generieke service op; kopieer geen complete oude bestanden.
6. Bouw een ongewijzigde baseline.
7. Bouw met hostpatches.
8. Bouw beide mods tegen de nieuwe SDK en `libmain.so`.
9. Voer ABI-, catalogus-, fact- en device-smoketests uit.
10. Publiceer pas wanneer `25-ACCEPTANCE-CRITERIA.md` groen is.

## ABI-versies

Iedere service heeft een major/minor-versie:

- breaking wijziging: major verhogen;
- alleen functies aan het eind toevoegen: minor verhogen;
- bestaande veldbetekenis nooit stil wijzigen;
- struct heeft `ServiceHeader` en `struct_size`;
- importers vragen een minimale minor;
- contracttests bouwen oude testconsumers tegen de nieuwe host.

## Submodules

De igawa-fork gebruikt een eigen Aurora-submodule. Behandel de gitlink als vendorcode. Een upstreamwijziging van Aurora wordt eerst in een aparte branch geïntegreerd. RetroAchievements-code mag niet in Aurora worden geplaatst.

## Geen automatische publicatie

Een bot mag integrationbranches en rapporten maken, maar geen productie-APK publiceren zonder geslaagde device- en live-Casual-validatie. Automatisch live awards testen is verboden.
