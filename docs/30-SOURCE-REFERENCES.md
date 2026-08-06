# Primaire bronverwijzingen

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

Controleer actuele versies bij de start van de implementatie. De onderstaande baseline is gepind voor reproduceerbaarheid.

## Dusklight dual-screen fork

- Repository: https://github.com/igawa6/dusklight
- Branch: https://github.com/igawa6/dusklight/tree/dual-screen-v2
- Baseline commit: https://github.com/igawa6/dusklight/commit/0e181e7f201cdad2430b4c9a974984ee95d3078f
- Baseline release: https://github.com/igawa6/dusklight/releases/tag/v1.4.1-ds-2.6
- Modding docs: https://github.com/igawa6/dusklight/blob/dual-screen-v2/docs/modding.md
- Android README: https://github.com/igawa6/dusklight/blob/dual-screen-v2/platforms/android/README.md
- Mod template: https://github.com/igawa6/dusklight/tree/dual-screen-v2/mods/template_mod
- Mod API: https://github.com/igawa6/dusklight/blob/dual-screen-v2/include/mods/api.h
- Service helpers: https://github.com/igawa6/dusklight/blob/dual-screen-v2/include/mods/service.hpp
- Mod SDK CMake: https://github.com/igawa6/dusklight/blob/dual-screen-v2/cmake/ModSDK.cmake
- Android Activity: https://github.com/igawa6/dusklight/blob/dual-screen-v2/platforms/android/app/src/main/java/com/twilitrealm/dusk/DuskActivity.java
- Android HTTP helper: https://github.com/igawa6/dusklight/blob/dual-screen-v2/platforms/android/app/src/main/java/com/twilitrealm/dusk/DuskHttpClient.java
- Disc validation: https://github.com/igawa6/dusklight/blob/dual-screen-v2/src/dusk/iso_validate.cpp
- Existing local achievements: https://github.com/igawa6/dusklight/blob/dual-screen-v2/src/dusk/achievements.cpp

## Canonical Dusklight

- Repository: https://github.com/TwilitRealm/dusklight
- Gebruik canonical main voor vooruitlopende compatibiliteitsanalyse, niet als ongepinde productbasis.

## RetroAchievements

- Twilight Princess game page: https://retroachievements.org/game/3934
- Supported hashes: https://retroachievements.org/game/3934/hashes
- Developer docs: https://docs.retroachievements.org/developer-docs/
- API docs: https://api-docs.retroachievements.org/

## rcheevos

- Repository: https://github.com/RetroAchievements/rcheevos
- Gepinde release: https://github.com/RetroAchievements/rcheevos/releases/tag/v12.4.0
- Tagbron: https://github.com/RetroAchievements/rcheevos/tree/v12.4.0
- Client API: https://github.com/RetroAchievements/rcheevos/blob/v12.4.0/include/rc_client.h
- User/session API: https://github.com/RetroAchievements/rcheevos/blob/v12.4.0/include/rc_api_user.h
- Runtime/game/award API: https://github.com/RetroAchievements/rcheevos/blob/v12.4.0/include/rc_api_runtime.h
- Hash API: https://github.com/RetroAchievements/rcheevos/blob/v12.4.0/include/rc_hash.h
- GameCube hashimplementatie: https://github.com/RetroAchievements/rcheevos/blob/v12.4.0/src/rhash/hash_disc.c
- Licentie: https://github.com/RetroAchievements/rcheevos/blob/v12.4.0/LICENSE

## Twilight Princess decompilatie

- Repository: https://github.com/zeldaret/tp

Gebruik deze bron voor semantische gamekennis en symbolnamen. Kopieer geen originele assets naar de eigen repository.

## Android

- ADB documentatie: https://developer.android.com/tools/adb
- Android Keystore: https://developer.android.com/privacy-and-security/keystore
- App signing: https://developer.android.com/studio/publish/app-signing

## Brongebruik

- Citeer en pin dependencies.
- Neem geen GPL-code uit Dolphin over in een anders gelicentieerde module zonder een bewuste licentiekeuze.
- Gebruik rcheevos onder MIT met notice.
- Verifieer web- en repositorygegevens opnieuw wanneer de implementatie later dan de documentdatum start.
