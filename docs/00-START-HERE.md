# Start hier

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Doel van de eerste sessie

De eerste sessie verandert nog geen achievementregels en verstuurt geen awards. Zij bewijst dat de werkruimte veilig is, de disc correct is, de toolchain werkt en de AYN Thor via ADB bereikbaar is.

## Verplichte preflight

De agent voert deze controles zonder vragen uit:

1. Bepaal de absolute projectroot. De root is de map die `docs/90-GOAL-PROMPT.md` bevat.
2. Zoek in de ISO folder of recursief maximaal twee niveaus diep naar `.iso`, `.gcm` en `.rvz`.
3. Open kandidaatbestanden alleen read-only.
4. Lees de eerste zes bytes van elke GameCube-image en selecteer uitsluitend `GZ2E01`.
5. Weiger een image met een andere game-ID.
6. Bereken later met `rcheevos/rhash` de officiële RA-hash; de Dusklight-XXH3-controle is geen RA-identiteit.
7. Controleer dat `docs/ra.md` bestaat en niet door Git wordt gevolgd.
8. Parse `RetroAchievements user:` en `pass:` case-insensitief, zonder de waarden uit te voeren.
9. Zet bestandsrechten op `0600` waar het hostbesturingssysteem dit ondersteunt.
10. Controleer `git check-ignore -v docs/ra.md` en de geselecteerde ISO.
11. Controleer `adb devices -l`.
12. Wanneer ADB `unauthorized` meldt, ga door met host-side werk, start de ADB-server opnieuw en probeer later opnieuw. Vraag de gebruiker niet om alternatieve taken.
13. Leg alle niet-geheime resultaten vast in `docs/STATUS.md`.

## Eerste directory-initialisatie

De agent maakt minimaal:

```text
src/dusklight/
src/ra-integration/
third_party/rcheevos/
tools/ra-catalog/
tools/rhash-cli/
scripts/
tests/unit/
tests/fixtures/
tests/device/
artifacts/apk/
artifacts/mods/
artifacts/reports/
logs/
device-captures/
.state/private/
```

## Eerste Git-status

Gebruik een lokale Git-repository in `Dusk/` als die nog niet bestaat. Commit nooit:

- de ISO of een afgeleide discimage;
- `docs/ra.md`;
- wachtwoord, token of volledige requestbody;
- Android-keystore;
- userdata, saves of screenshots die persoonlijke gegevens bevatten;
- volledige RetroAchievements-serverresponses wanneer die tokens bevatten.

De bronclone van Dusklight mag een subdirectory met een eigen `.git` zijn. De overkoepelende projectrepository volgt alleen patches, documentatie, scripts en eigen modbroncode. Een andere geldige aanpak is één forkcheckout als projectroot; de agent kiest de minst destructieve variant en documenteert die in `docs/STATUS.md`.

## Eerste technische successen

De eerste milestone is pas geslaagd als:

- `rcheevos v12.4.0` lokaal reproduceerbaar bouwt;
- een `rhash-cli` de geselecteerde disc kan lezen;
- de hash exact de goedgekeurde USA-hash is;
- de ongewijzigde Dusklight-baseline voor Android ARM64 bouwt;
- een debug-APK kan worden geïnstalleerd of, bij een signerconflict, een afwijkende development application ID gebruikt;
- de app via ADB met `--dvd` en `--mods` kan worden gestart;
- een lege template-mod laadt en in logcat meldt dat hij actief is;
- nog geen echte awardrequest kan worden gegenereerd.

## Stopvoorwaarden

Een agent stopt niet bij een gewone compilefout. Hij reduceert de fout, maakt een regressietest en gaat door. Alleen externe blokkades mogen als blokkade worden geregistreerd, bijvoorbeeld een fysiek niet-geautoriseerd USB-device of langdurig onbereikbare RetroAchievements-infrastructuur. In dat geval moet alle overige host-side implementatie en testdekking worden afgerond.
