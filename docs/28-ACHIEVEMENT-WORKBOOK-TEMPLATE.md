# Achievementwerkblad-template

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

Kopieer dit blok per achievement naar een intern werkbestand of laat de catalogustool het genereren.

## Identiteit

```text
Achievement ID:
Set ID:
Set type:
Title:
Description:
Points:
Server updated:
Server definition SHA-256:
Mapping revision:
Status:
```

## Semantische interpretatie

Beschrijf exact welk feit vereist is. Vermijd een parafrase die voorwaarden verliest.

```text
Vereist feit:
Niet voldoende:
Toegestane save/load-situatie:
Relevante volgorde:
Relevante tijdsgrens:
Relevante schade-/item-/actiebeperkingen:
```

## Detectorcategorie

Kies één primaire categorie:

```text
state / edge / attempt / aggregate / counter / sequence
```

## Gamebronnen

```text
Native functies/accessors:
Savevelden/eventbits:
Actor/procedure:
Stage/room/layer:
Hookpunten:
Snapshotvelden:
```

## Attemptmodel

Indien van toepassing:

```text
Startconditie:
Activeconditie:
Failcondities:
Completionconditie:
Abandoncondities:
Pause/loadingbeleid:
Persistencebeleid:
```

## Evidence

```json
{
  "source": "",
  "stage": "",
  "room": 0,
  "sequence": 0
}
```

Leg maximumgrootte en privacy vast.

## `allow_on_load`

```text
Waarde: true/false
Motivering:
Negatieve loadtest:
```

## Testmatrix

```text
Positieve trace:
Negatieve trace 1:
Negatieve trace 2:
Duplicate test:
Save reload test:
Stage exit test:
Process generation test:
On-device scenario:
```

## Review

```text
Definitionhash gelijk:
Detectorreview:
Negative coverage:
Device verified:
Live-ready beslissing:
Opmerkingen:
```

## Wijzigingsgeschiedenis

```text
Datum:
Oude revision:
Nieuwe revision:
Reden:
Tests toegevoegd/aangepast:
```
