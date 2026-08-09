# ADB- en AYN Thor-runbook

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Device discovery

```bash
adb start-server
adb devices -l
adb shell getprop ro.product.manufacturer
adb shell getprop ro.product.model
adb shell getprop ro.product.cpu.abi
adb shell getprop ro.build.version.release
adb shell wm size
adb shell wm density
adb shell dumpsys display > device-captures/display.txt
```

Selecteer automatisch één `device`. Bij meerdere devices gebruikt de agent `ANDROID_SERIAL` of kiest het apparaat waarvan model/manufacturer op de Thor wijst. Bij ambiguïteit kiest hij geen willekeurig device maar voert hosttests uit en registreert de devicegate als openstaand.

## Installatie

```bash
adb install -r -d artifacts/apk/<arm64-debug.apk>
```

Bij signerconflict:

- verwijder niet automatisch de bestaande igawa-app en diens data;
- gebruik de development application ID;
- rebuild en installeer naast de bestaande app.

## Testdirectories

Gebruik bij voorkeur app-external storage:

```text
/storage/emulated/0/Android/data/<PACKAGE>/files/ra-test/
├── game/GZ2E01.iso
├── mods/ra-core.dusk
├── mods/tp-gz2e01-ra.dusk
└── captures/
```

Maak met:

```bash
adb shell "mkdir -p /sdcard/Android/data/$PACKAGE/files/ra-test/{game,mods,captures}"
```

## ISO-transfer

Vergelijk bestandsgrootte en een lokale transporthash vóór volledige push. Push alleen wanneer afwezig of gewijzigd:

```bash
adb push "$ISO" "/sdcard/Android/data/$PACKAGE/files/ra-test/game/GZ2E01.iso"
```

De ISO blijft buiten Git en artifacts. Een push kan lang duren; toon voortgang maar geen toekomstbelofte.

## Moddeploy

```bash
adb push artifacts/mods/ra-core.dusk "/sdcard/Android/data/$PACKAGE/files/ra-test/mods/"
adb push artifacts/mods/tp-gz2e01-ra.dusk "/sdcard/Android/data/$PACKAGE/files/ra-test/mods/"
```

## Launch

```bash
ARGS="--dvd /sdcard/Android/data/$PACKAGE/files/ra-test/game/GZ2E01.iso --mods /sdcard/Android/data/$PACKAGE/files/ra-test/mods --backend vulkan --develop"
adb shell am force-stop "$PACKAGE"
adb shell "am start -n $PACKAGE/dev.twilitrealm.dusk.DuskLauncherActivity --es dusk_args '$ARGS'"
```

## Bundled 0.26.0 launch

De 0.26.0 Debug- en Release-APK's bevatten byte-identieke assets
`ra-core.dusk` en `tp-gz2e01-ra.dusk`. Gebruik voor deze bundled variant geen
`--mods`:

```bash
APK=artifacts/apk/dusklight-ra-dev-v1.4.1-ds-2.6-ra.0.1.3-arm64-debug.apk
PACKAGE=dev.dusklight.ra.dev
ARGS="--dvd /sdcard/Android/data/$PACKAGE/files/ra-test/game/GZ2E01.iso --backend vulkan --develop"
adb install -r "$APK"
adb shell am force-stop "$PACKAGE"
adb shell "am start -n $PACKAGE/dev.twilitrealm.dusk.DuskLauncherActivity --es dusk_args '$ARGS'"
```

Bij launch extraheert `DuskActivity` de twee ingebedde `.dusk`-assets
transactioneel naar app-private opslag voordat `SDL_main` start. Een externe
`--mods`-map is voor deze bundled launch niet nodig.

Voor stagesmoketests:

```text
--stage F_SP103,0,0,-1
--load-save 1
```

Gebruik alleen lokale saves en valideer dat het betreffende testscenario werkelijk geschikt is.

## Logcapture

```bash
adb logcat -c
adb shell am start ...
PID=$(adb shell pidof -s "$PACKAGE" | tr -d '\r')
adb logcat --pid="$PID" -v threadtime | tee logs/device-current.log
```

Gebruik daarnaast tags voor Java helpers en native logs. Redigeer logs voordat ze naar publieke artifacts gaan.

## Companion screenshot

Debugbuilds ondersteunen:

```bash
adb shell am broadcast -a "$PACKAGE.DUMP" -p "$PACKAGE" --es name ra-smoke.png
```

Zoek de externe files directory en pull de afbeelding. Gebruik screenshotvalidatie voor UI-aanwezigheid, niet voor achievementbewijs.

## Process-deathtest

1. Start een mocktransporttest met een durable pending intent.
2. Force-stop direct na intentwrite en vóór mocksuccess.
3. Start opnieuw.
4. Controleer dat intent één keer wordt hervat.
5. Doe dit nooit met een synthetische intent tegen de echte RA-host.

## Suspend/resume

Test:

- home en terug;
- scherm uit/aan;
- kabel los/vast;
- tweede display lifecycle;
- process background kill;
- netwerk uit/aan.

Controleer dat geen dubbele ping- of awardburst ontstaat.
