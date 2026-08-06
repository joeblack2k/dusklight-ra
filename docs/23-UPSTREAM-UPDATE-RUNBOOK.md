# Runbook voor nieuwe upstream- of igawa-release

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Trigger

Dit runbook wordt uitgevoerd wanneer:

- igawa6 een nieuwe dual-screen-release publiceert;
- canonical Dusklight een relevante mod-SDK- of Androidwijziging heeft;
- `rcheevos` een nieuwe officiële release heeft;
- RetroAchievements de gamecatalogus of definitions wijzigt.

## Release-inspectie

Leg vast:

- nieuwe tag en commit;
- release datum;
- APK checksum;
- commits sinds vorige baseline;
- wijzigingen aan modloader, SDK, GameABIConfig, Android shell, HTTP, disc en game state;
- submodulewijzigingen;
- RA catalogusdiff.

## Baseline eerst

Bouw de nieuwe vendorrelease zonder onze patches. Wanneer dat al faalt, los geen vendorprobleem op in de RA-patchstack zonder aparte commit en duidelijke notitie.

## Patchstack toepassen

Pas generieke hostcommits één voor één toe. Na iedere commit:

- configure/build;
- servicecontracttests;
- indien Android/Java geraakt: APK smoke.

Bij conflict herschrijf de patch tegen de nieuwe architectuur; forceer geen oude complete file.

## Modrebuild

Bouw `ra-core` en provider tegen:

- nieuwe SDK headers;
- nieuwe `libmain.so`;
- nieuwe host service minors.

Controleer host build-ID en service imports. Oude mod mag alleen blijven werken wanneer de ABI dat expliciet garandeert.

## Providerregressie

Risicobestanden:

- save- en inventorystructuren;
- actorprocedures;
- eventbits;
- stage services;
- hookable function symbols;
- frame/lifecyclevolgorde.

Voer alle fact replaytests uit en daarna een geselecteerde on-device hookmatrix.

## RA-catalogusdiff

`catalog-sync` maakt een diff:

```text
added achievements
removed achievements
changed definitions
changed points/type/title/description
new subsets
leaderboard changes
```

Een gewijzigde definition blokkeert de mapping tot review. Een alleen gewijzigde titel hoeft de detector niet te blokkeren, maar catalogus en UI worden bijgewerkt.

## `rcheevos`-update

Update niet automatisch naar `develop`. Gebruik een officiële release. Lees changelog, bouw protocoltests tegen oud en nieuw, controleer requestserialisatie en responseownership. Houd rollback eenvoudig door de dependencycommit in één commit te wijzigen.

## Device acceptance

Nieuwe vendorbaseline vereist minimaal:

- install/update over vorige eigen release;
- bestaande token decryptbaar;
- queue schema migratie;
- bestaande saves/datafolder bruikbaar;
- dual-screen en swap regressie;
- gamehash onveranderd;
- actieve sessie;
- één echte, nog niet behaalde Casual-achievement alleen wanneer een geschikt normaal gameplaymoment beschikbaar is.

Een release zonder beschikbare echte unlock kan worden uitgebracht wanneer alle andere tests groen zijn en de awardcode sinds de vorige bewezen release niet semantisch is gewijzigd. Documenteer dit.
