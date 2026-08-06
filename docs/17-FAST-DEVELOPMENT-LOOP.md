# Snelle ontwikkellus

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Doel

Een wijziging aan achievementlogica mag niet telkens een volledige Dusklight-APK-build en ISO-copy vereisen.

## Lussen

### Loop A: pure unit test

```bash
cmake --build build/host-tests --target test
ctest --test-dir build/host-tests --output-on-failure
```

Gebruik voor parsers, state machines, definitiongates, queue en retries.

### Loop B: fact replay

```bash
scripts/replay-facts.sh tests/fixtures/<trace>.json
```

Geen APK, device of live account.

### Loop C: desktop Dusklight smoke

Bouw Linux/desktop wanneer beschikbaar, laad dezelfde `.dusk`-mods en gebruik `--stage`/`--load-save`. Dit is sneller voor hooks en ABI-fouten. Een desktoppass vervangt de Thor-test niet.

### Loop D: Android mod-only

1. Bouw alleen `ra-core.dusk` of provider.
2. `adb push` gewijzigd bestand.
3. Force-stop app.
4. Start met dezelfde `--dvd` en `--mods`.
5. Capture gefilterde logcat.

Host-APK wordt niet herbouwd zolang service-ABI en gamehostcode ongewijzigd zijn.

### Loop E: Android hostpatch

Alleen bij host-, Java-, JNI- of SDK-headerwijziging:

1. native host build;
2. stage JNI libs;
3. Gradle debug APK;
4. install;
5. push mods;
6. full smoke.

## Scriptinterface

Maak uniforme scripts:

```text
scripts/bootstrap.sh
scripts/build-host.sh [debug|release]
scripts/build-mods.sh [all|ra-core|tp]
scripts/test-host.sh
scripts/test-facts.sh [filter]
scripts/deploy-device.sh [--host] [--mods]
scripts/run-device.sh [--stage ...] [--load-save ...]
scripts/collect-device.sh
scripts/status.sh
```

Ieder script is idempotent, accepteert `ANDROID_SERIAL`, gebruikt paths relatief aan projectroot en schrijft een korte machineleesbare resultfile.

## Change classification

De agent classificeert gewijzigde bestanden:

- alleen docs/mappings/fixtures: unit + replay;
- providerbron: providerbuild + unit + replay + mod-only device;
- ra-corebron: corebuild + unit + mocktransport + mod-only device;
- serviceheader/host: full host en APK;
- Java/manifest/Gradle: full APK en install;
- releaseconfig: volledige acceptance suite.

## Caching

Gebruik:

- Ninja incremental builds;
- ccache/sccache indien aanwezig;
- aparte builddirs per ABI en buildtype;
- gepinde dependencycheckout;
- geen gedeelde CMake cache tussen host en mods.

## Automatische diagnose

Bij een mislukte device-run verzamelt het script automatisch:

- `adb devices -l`;
- package info;
- laatste logcat;
- tombstone/dropbox-referenties waar toegankelijk;
- `dumpsys activity top`;
- `dumpsys display`;
- aanwezige modbestanden en groottes;
- app version code/name;
- geen credentials of ISO-inhoud.
