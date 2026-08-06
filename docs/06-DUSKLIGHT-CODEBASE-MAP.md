# Dusklight-codebasekaart

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Baselinebestanden

### Moddocumentatie en SDK

- `docs/modding.md`: `.dusk`-formaat, services, hooks en lifecycle.
- `mods/template_mod/`: kleinste werkende code-mod.
- `sdk/CMakeLists.txt`: standalone mod-SDK.
- `cmake/ModSDK.cmake`: native bibliotheeknaam, Android-linkage en bundling.
- `cmake/GameABIConfig.cmake`: game-ABI-compiledefinitions en public headers.

### Modloader

- `src/dusk/mods/loader/loader.cpp`: discovery, native load, dependencyvolgorde, update en shutdown.
- `src/dusk/mods/svc/registry.cpp`: built-in services en import/exportresolutie.
- `sdk/include/mods/api.h`: stabiele mod-ABI.
- `sdk/include/mods/svc/*.h`: servicecontracten.

### Gameframe

- `src/f_ap/f_ap_game.cpp`: `duskExecute`, modloader-tick, game management en lokale achievementtick.
- `src/m_Do/m_Do_main.cpp`: command-line parsing, discopen, datafolders en modsearchdirs.

### Disc en identificatie

- `src/dusk/iso_validate.cpp`: Dusklight-discinspectie en XXH3-validatie. Deze hash is niet de RA-hash.
- Aurora/NOD DVD-laag: logische discdata en compressed image support.

### Android

- `platforms/android/README.md`: toolchain en buildstappen.
- `platforms/android/app/build.gradle`: application ID, SDK-levels, ABI-splits en versioning.
- `platforms/android/app/src/main/AndroidManifest.xml`: activities en permissies.
- `DuskActivity.java`: ADB args, dual display, file access en debug screenshotreceiver.
- `DuskHttpClient.java`: huidige HTTPS GET-helper, uit te breiden met POST.
- `src/dusk/http/android.cpp`: JNI-backend voor de huidige GET-helper.

### Bestaande lokale achievements

- `include/dusk/achievements.h`
- `src/dusk/achievements.cpp`

Deze code is bruikbaar als bron van semantische observaties, maar blijft functioneel gescheiden van RetroAchievements. Vermijd dubbele namen in UI en logs.

## Belangrijke launchopties

De baseline ondersteunt:

```text
--dvd <pad>
--mods <map>
--backend vulkan
--cvar <key=value>
--develop
--load-save <1-3>
--stage <STAGE,ROOM,POINT,LAYER>
```

Gebruik deze opties voor geautomatiseerde testflows. Omdat `--mods` een externe map kan aanwijzen, hoeft een wijziging aan alleen de `.dusk`-mods niet telkens in de APK te worden gebundeld.

## Android modsearch

Op Android zoekt Dusklight:

- de expliciete `--mods`-map, of anders `ConfigPath/mods`;
- daarna de uit APK-assets geëxtraheerde `CachePath/bundled_mods`.

Voor snelle ontwikkeling verdient een ADB-bereikbare expliciete `--mods`-map de voorkeur. Productiereleases kunnen beide mods bundelen.

## Invasiviteitsbudget

Hostwijzigingen worden bij voorkeur beperkt tot:

- nieuwe serviceheaders onder `sdk/include/mods/svc/`;
- serviceimplementaties onder `src/dusk/mods/svc/`;
- registratie in de serviceregistry;
- Android Java/JNI-helper voor POST en keystore;
- discservice-adapter;
- tests en buildregels.

Game-specifieke wijzigingen in actor-, save- of stagebestanden zijn alleen toegestaan wanneer een generieke accessor of hook niet volstaat. Iedere dergelijke touchpoint krijgt een toelichting in `docs/STATUS.md`.
