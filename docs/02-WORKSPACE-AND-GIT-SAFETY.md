# Werkruimte en Git-veiligheid

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Dreigingsmodel

De lokale werkruimte bevat drie typen gevoelige gegevens:

- een auteursrechtelijk beschermde GameCube-discimage;
- RetroAchievements-accountgegevens;
- Android signing- en devicegegevens.

Een normale fout zoals `git add .`, een te brede logregel of een CI-artifact kan deze gegevens lekken. Veiligheid is daarom een buildvereiste, geen latere opschoning.

## Vereiste `.gitignore`

De meegeleverde root-`.gitignore` is leidend. De agent voegt daarnaast repositoryspecifieke regels toe wanneer buildsystemen nieuwe output introduceren. Minimaal worden genegeerd:

```gitignore
/*.iso
/*.gcm
/*.rvz
/docs/ra.md
/docs/*.token*
/.secrets/
/.state/private/
*.jks
*.keystore
/build/
/out/
/artifacts/
```

## Pre-commit secret guard

Maak `scripts/check-no-secrets.sh` dat faalt wanneer gestagede bestanden bevatten:

- `RetroAchievements user:` gevolgd door een niet-placeholderwaarde;
- `pass:` gevolgd door een niet-placeholderwaarde;
- `api_token`, `Token=`, `password=` of vergelijkbare velden;
- een 32- of 64-tekens token in bekende RA-requestcontext;
- de basename, grootte of SHA van de lokale ISO wanneer de eigenaar dit niet expliciet als niet-geheim heeft aangemerkt;
- private signingbestanden.

Het script moet zowel bestandsnamen als inhoud inspecteren. Voeg het toe als optionele Git-hook en als verplichte CI-stap.

## ISO-regels

- Open de ISO read-only.
- Maak nooit een gepatchte kopie in de repository.
- Gebruik geen `cp` naar build-, artifact- of testfixturemappen.
- Testtools krijgen het pad via environment of een niet-gecommitteerde statefile.
- Log alleen game-ID, RA-hash en bestandsgrootte wanneer nodig; log niet automatisch het volledige lokale pad in publieke rapporten.
- Een testfixture mag geen blokken uit de ISO bevatten.

## Credentials-regels

- `docs/ra.md` blijft lokaal.
- Het wachtwoord mag alleen in process memory bestaan tijdens login of tokenbootstrap.
- Het wachtwoord mag niet in command-line arguments, environment dumps, shell history, CMake cache, Gradle properties, ADB logcat of crashreports voorkomen.
- Een succesvolle login levert een API-token; gebruik daarna het token.
- De app wist een tijdelijk bootstrapbestand na verwerking, ook bij mislukte login.
- Het token wordt in Android Keystore-beschermde storage bewaard.

## Shellveiligheid

Alle scripts gebruiken:

```bash
set -Eeuo pipefail
IFS=$'\n\t'
umask 077
```

Quote elk pad. Gebruik tijdelijke mappen met `mktemp -d` en een `trap` om ze te wissen. Geef secrets via stdin of file descriptor, nooit in argv.

## Logredactie

Implementeer één centrale redactiefunctie. Zij maskeert:

- `u=`, `t=`, `p=`, `password`, `token`, `api_token`;
- Authorization-headers;
- volledige POST-body's naar RetroAchievements;
- inhoud van `ra.md`;
- bootstrap JSON.

De transportlaag logt alleen:

- requesttype;
- hostnaam;
- HTTP-status;
- duur;
- bodygrootte;
- retrynummer;
- RA-resultaatcode zonder gevoelige payload.

## CI-regels

De publieke CI mag bouwen zonder ISO en zonder RA-account. Alle synthetische tests gebruiken mocks. Device- en live-accounttests draaien alleen lokaal of in een beveiligde private runner met expliciete secrets. Live awardtests zijn ook daar verboden; echte awards ontstaan alleen door echte gameplay.
