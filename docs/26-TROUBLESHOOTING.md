# Troubleshooting

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## ADB toont `unauthorized`

- `adb kill-server && adb start-server`.
- Controleer kabel en USB-mode.
- Blijf hosttests uitvoeren.
- Retry `adb devices -l` periodiek.
- Geen destructieve reset van het device uitvoeren.

## `adb install` meldt signature mismatch

De bestaande app gebruikt een andere key. Gebruik de eigen debug application ID. Verwijder niet automatisch de bestaande app; uninstall kan interne saves wissen.

## Provider authority conflict

Een tweede app met andere application ID maar hardcoded documentproviderauthority botst. Vervang authority door `${applicationId}.documents` en update alle interne verwijzingen.

## `add_mod` meldt `DUSK_GAME_SOLIB is not set`

Geef bij een standalone Android-modbuild het exacte pad naar de host `libmain.so` uit dezelfde build/SHA. Meng geen release- en debughost.

## Mod wordt niet gevonden

Controleer:

- `.dusk` is een geldige ZIP;
- `mod.json` op root;
- native library heeft verwachte Android/archnaam;
- `--mods` wijst naar een map, niet naar een bestand;
- app heeft leesrecht;
- logcat toont mod search directories;
- serviceimports bestaan.

## Native mod laadt niet

Gebruik:

```bash
unzip -l mod.dusk
readelf -h android-aarch64.so
readelf -d android-aarch64.so
readelf -Ws android-aarch64.so | grep mod_
```

Controleer exports `mod_meta`, `mod_ctx`, `mod_initialize`, `mod_update`, `mod_shutdown` en ABI.

## HTTP GET werkt maar login niet

De huidige baselinehelper ondersteunt alleen GET. Login en award gebruiken POST-data. Implementeer `HttpService` en Java/JNI POST voordat live protocol wordt getest.

## RA-hash wijkt af

- Controleer dat `rcheevos/rhash` wordt gebruikt.
- Controleer disc-ID `GZ2E01`.
- Gebruik geen Dusklight XXH3-waarde.
- Controleer of image is gepatcht, getrimd of een andere revision bevat.
- Activeer awards niet bij mismatch.

## Cataloguscount wijkt af van documentatie

De server kan zijn gewijzigd. De runtimecatalogus is leidend. Genereer diff, update expected metadata en blokkeer gewijzigde definitions tot review.

## Achievement wordt dubbel waargenomen

Controleer:

- edge detector versus state poll;
- fact fingerprint;
- pending achievementindex;
- remote unlockunion;
- provider reload/session generation;
- hook dubbel geregistreerd.

## Achievement wordt op load onterecht unlocked

Zet `allow_on_load: false`, vereist een edge of attempt en voeg een negatieve loadfixture toe. Een savebit is niet automatisch bewijs van de vereiste manier.

## Achievement wordt niet verstuurd bij offline recovery

Controleer durable queue, tokenstatus, sessionstart, definitionrevision, `next_retry`, clock en remote reconciliation. Forceer geen handmatige live award; herstel het queuepad.

## Definition changed

Dit is correct fail-closed gedrag. Haal nieuwe metadata op, vergelijk semantiek, pas mapping en tests aan, verhoog detectorrevision en zet pas daarna `live-ready`.

## App crasht bij shutdown/reload

Waarschijnlijk callback of worker na native unload. Stop nieuwe requests, annuleer, join workers, drain completionqueue en verwijder hooks vóór de bibliotheek wordt losgekoppeld.

## Dual-screen wordt zwart

Controleer dat hostpatches geen main frame submission achter een companioncodepad plaatsen. Test altijd dual-screen aan én uit. Verzamel `dumpsys display`, display scanlogs en screenshot.

## Password verschijnt in logs

Stop onmiddellijk live tests, roteer wachtwoord/token waar passend, verwijder logs en artifacts, verbeter centrale redaction en voeg de exacte vorm als regressietest toe.
