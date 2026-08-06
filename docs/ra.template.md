# Lokale RetroAchievements-credentials — template

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

Dit bestand is een template. Maak lokaal een apart bestand `ra.md` in dezelfde map. `ra.md` staat in `.gitignore` en mag nooit worden gecommit, geüpload of opgenomen in logs.

```text
RetroAchievements user: VUL_HIER_DE_GEBRUIKERSNAAM_IN
pass: VUL_HIER_HET_WACHTWOORD_IN
```

Na succesvolle login bewaart de uiteindelijke Android-client alleen het token in beveiligde opslag. Het wachtwoord wordt niet in de APK, config, queue of artifacts opgeslagen.
