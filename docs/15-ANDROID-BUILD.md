# Android build- en packagingrunbook

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Toolchain

Baselinevereisten:

- Android SDK;
- Android NDK volgens de Dusklight-preset, baselinevoorbeeld `29.0.14206865`;
- JDK 17 of nieuwer;
- CMake 3.25 of nieuwer;
- Ninja;
- Python 3;
- ADB/platform-tools.

Detecteer installaties automatisch via `ANDROID_HOME`, `ANDROID_SDK_ROOT`, Android Studio-locaties en `sdkmanager`. Installeer ontbrekende packages waar tooling en rechten dit toelaten.

## Environment

```bash
export ANDROID_HOME="${ANDROID_HOME:-$HOME/Android/Sdk}"
export ANDROID_NDK_VERSION="29.0.14206865"
export ANDROID_NDK="$ANDROID_HOME/ndk/$ANDROID_NDK_VERSION"
export JAVA_HOME="${JAVA_HOME:-/usr/lib/jvm/java-17-openjdk}"
export PATH="$ANDROID_HOME/platform-tools:$ANDROID_HOME/cmdline-tools/latest/bin:$JAVA_HOME/bin:$PATH"
```

Schrijf een gegenereerd `scripts/env-android.sh` zonder secrets.

## Baseline native build

Vanuit `src/dusklight`:

```bash
cmake --preset android-arm64
cmake --build --preset android-arm64 --parallel
```

Verwacht:

```text
build/android-arm64/Binaries/libmain.so
```

Bouw x86_64 alleen voor emulator/CI wanneer nuttig.

## Hostpatchbuild

Bouw eerst zonder patches en daarna met patches. Vergelijk:

- linkerfouten;
- APK-start;
- normale single-screen HUD;
- dual-screen output;
- modloader;
- appdata-migratie.

Een hostservicepatch mag het bestaande dual-screenpad niet overnemen of de main-present afhankelijk maken van een tweede display.

## JNI staging

Gebruik het repositoryscript onder `platforms/android/scripts/` om native libs in `app/src/main/jniLibs` te plaatsen. Controleer na staging met `find` en `readelf` dat alleen verwachte ABI's aanwezig zijn.

## Gradle

```bash
cd platforms/android
./gradlew :app:assembleDebug --stacktrace
```

De baseline maakt ABI-split APK's voor ARM64 en x86_64. Zoek de ARM64-output deterministisch in `app/build/outputs/apk/` en kopieer hem naar `artifacts/apk/` met buildmanifest.

## Development application ID

De igawa-release gebruikt `dev.twilitrealm.dusk` en een andere signing key. Om destructive uninstall of signerconflict te voorkomen gebruikt de RA-developmentbuild standaard een afwijkende application ID, bijvoorbeeld:

```text
dev.dusklight.ra.dev
```

De Java namespace kan gelijk blijven. Maak hardcoded authorities in het manifest parametrisch met `${applicationId}`. Productie gebruikt een stabiele eigen ID, bijvoorbeeld `dev.dusklight.ra`, tenzij de bestaande toestemming een specifieke ID voorschrijft.

## Versioning

Gebruik environment overrides:

```bash
export DUSK_VERSION="v1.4.1-ds-2.6-ra.0.1.0"
export DUSK_VERSION_CODE="1040126010"
```

De agent definieert een monotone codeformule en test dat een nieuw artifact nooit een lagere code krijgt dan een eerder eigen artifact.

## Bundled mods

Voor productie kunnen `ra-core` en de TP-provider met `BUNDLE` in de hostbuild worden opgenomen. Android pakt gebundelde mods als assets en DuskActivity extraheert ze naar interne cache vóór game start.

Voor ontwikkeling gebruikt de agent externe `.dusk`-bestanden via `--mods`, zodat modwijzigingen geen APK-rebuild vereisen.

## Artifactmanifest

Iedere APK krijgt een naastliggend JSON/Markdown-manifest met:

- application ID;
- version name/code;
- igawa commit;
- hostpatch commit;
- ra-core commit;
- provider commit;
- rcheevos tag/commit;
- buildtype;
- ABI;
- SHA-256;
- testsummary;
- mappingcoverage;
- secretscanresultaat.
