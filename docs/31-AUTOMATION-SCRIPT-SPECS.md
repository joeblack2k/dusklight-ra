# Specificaties voor automatiseringsscripts

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

De agent materialiseert deze scripts onder `Dusk/scripts`. Zij zijn idempotent, gebruiken projectrootdetectie en schrijven een korte resultfile onder `.state/`.

## `bootstrap.sh`

Taken:

- maak directories;
- init Git indien nodig;
- controleer ignores;
- clone/fetch vendor en rcheevos;
- checkout gepinde commits;
- detecteer Android SDK/NDK/JDK/CMake/Ninja/ADB;
- schrijf `versions.lock` en `scripts/env-android.sh`;
- parse credentials alleen voor aanwezigheid, niet tonen;
- detecteer ISO via `GZ2E01` header;
- run secret guard.

Exit alleen nonzero bij een echte lokale fout. Een niet-bereikbaar device is warning, geen bootstrapfailure.

## `check-no-secrets.sh`

Inspecteer:

- tracked en staged files;
- artifact names;
- logs;
- APK contents via `unzip -l` en strings waar praktisch;
- credentialmarkers;
- tokenpatterns;
- ISO-extensies;
- keystores.

Ondersteun `--staged`, `--tree` en `--artifacts`.

## `find-disc.py`

- zoek maximaal configureerbare depth;
- lees header read-only;
- selecteer `GZ2E01`;
- schrijf pad alleen naar `.state/private/disc-path` met `0600`;
- stdout toont alleen status en basename optioneel;
- geen kopie.

## `build-rhash.sh`

Bouw host `rhash-cli` tegen gepinde rcheevos en voer hash uit. Schrijf geredigeerde JSON naar `.state/disc-identity.json`.

## `sync-catalog.sh`

- lees credentials veilig;
- login wanneer nodig;
- fetch game sets/catalogus;
- schrijf alleen publieke metadata;
- bereken definitionhashes;
- maak Markdowncatalogus en diff;
- geen awardrequestcodepad in deze tool.

## `build-host.sh`

Opties:

```text
--baseline
--patched
--debug
--release
--abi arm64-v8a|x86_64
```

Bouw exact één configuratie en schrijft artifactpaths.

## `build-mods.sh`

- selecteer mod(s);
- gebruik matching `libmain.so`;
- package `.dusk`;
- inspecteer ZIP en exports;
- schrijf SHA-256;
- run ABI smoke.

## `build-apk.sh`

- stage JNI libs;
- configureer application ID/buildtype/version;
- run Gradle;
- selecteer juiste ABI APK;
- verify manifest en signing;
- kopieer naar artifacts;
- run secret scan.

## `device-detect.sh`

- lijst devices;
- kies via `ANDROID_SERIAL` of modelmatch;
- schrijf gekozen serial naar `.state/device.env`;
- unauthorized is warning;
- meerdere onbekende devices is blocked-device, geen willekeurige keuze.

## `device-sync-disc.sh`

- bepaal remote pad;
- vergelijk grootte en optionele samplehash;
- push alleen bij wijziging;
- valideer remote grootte;
- verwijder nooit andere gebruikersfiles.

## `device-deploy.sh`

Opties:

```text
--apk
--mods
--credentials-bootstrap
--all
```

Bij signerconflict rebuildt het script met dev application ID; het uninstallt niet automatisch de vendorapp.

## `device-run.sh`

Bouw `dusk_args`, force-stopt eigen package, start fully qualified Activity en schrijft PID. Ondersteun stage/save/backend/cvars.

## `device-logs.sh`

Capture PID-filtered logcat plus status. Redigeer daarna. Behoud raw logs alleen onder ignored private directory.

## `device-capture.sh`

Trigger debug screenshotbroadcast, locate/pull result en verzamel display/activity dumps.

## `test-unit.sh`

Run native unit tests, protocol fixtures, mapping schema en secret tests.

## `test-facts.sh`

Run alle traces of filter op achievement/detector. Produceer JUnit en Markdownsummary.

## `test-device-smoke.sh`

- install/run;
- wacht op RA/mod initialized markers;
- inspecteer crash;
- capture screenshot/status;
- force-stop;
- geen live award.

## `test-live-session.sh`

Alleen:

- authenticatie;
- catalogus;
- hash;
- startsession Casual;
- ping;
- logout/restore.

Geen synthetische fact of award. Vereist expliciete compile-time production transport en test dat mockflags absent zijn.

## `release-check.sh`

Voert alle acceptancechecks uit en schrijft `artifacts/reports/release-readiness.md`. Exit nonzero bij één rood criterium.

## `status.sh`

Toont zonder secrets:

- versions;
- buildstatus;
- mappingcoverage;
- device status;
- laatste tests;
- artifacts;
- blockers.
