# Release, package-ID en signing

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Package-ID-strategie

De igawa-fork gebruikt `dev.twilitrealm.dusk` met een eigen signing key. Een andere key kan niet over die app installeren. Bescherm bestaande saves door standaard een eigen package-ID te gebruiken.

Aanbevolen:

```text
Debug:   dev.dusklight.ra.dev
Release: dev.dusklight.ra
```

De Java namespace mag `dev.twilitrealm.dusk` blijven zolang manifestcomponents volledig qualified zijn. Provider authorities en andere globale identifiers gebruiken `${applicationId}`.

## Data-isolatie

Een eigen package-ID betekent eigen appdata. De gebruiker wijst de RA-fork zelf naar de ISO of een custom datafolder. Migreer nooit automatisch de originele appdata zonder expliciete en veilige kopieerlogica.

## Signing key

- Genereer één releasekey buiten de repository.
- Bewaar backup offline.
- Zet alias en passwords niet in tracked Gradlefiles.
- Gebruik environment of private `keystore.properties`.
- Neem certificate SHA-256 op in release notes.
- Wissel niet van key tussen releases.

Voorbeeld keygeneratie:

```bash
keytool -genkeypair \
  -keystore .secrets/dusklight-ra-release.jks \
  -alias dusklight-ra \
  -keyalg RSA -keysize 4096 \
  -validity 10000
```

De agent mag een debugkey automatisch gebruiken. Hij genereert geen productiekey opnieuw wanneer er al een bestaat.

## Buildtypes

### Debug

- debuggable;
- ADB bootstrap toegestaan;
- mocktransport/fact injection compileerbaar;
- screenshotreceiver actief;
- andere application ID;
- nooit distributieartifact.

### Release candidate

- releaseoptimization;
- production transport;
- geen fact injection;
- geen debug bootstrap;
- eigen stable application ID;
- signed met releasekey of lokale candidatekey;
- volledige acceptance suite.

### Production

- exact dezelfde bron als geslaagde candidate;
- deterministic versionmanifest;
- releasekey;
- checksum en source tag;
- alleen Casual.

## Artifactinhoud

Een releasepakket bevat:

```text
Dusklight-RA-<version>-arm64.apk
ra-core-<version>.dusk
tp-gz2e01-ra-<version>.dusk
BUILD-MANIFEST.md
SHA256SUMS
LICENSES/
SOURCE-OFFER.md of bronverwijzingen
```

Wanneer mods in de APK zijn gebundeld, mogen losse mods toch als diagnoseartifact worden bewaard, maar de gebruiker hoeft ze niet apart te installeren.

## Licenties

- Dusklight baseline: controleer actuele repositorylicentie.
- `rcheevos`: MIT notice meeleveren.
- Neem geen Dolphin-broncode over; gebruik alleen gedragsreferentie en eigen implementatie.
- Bundel geen Nintendo-content en geen achievementbadges vooraf wanneer runtimecache volstaat.

## Releasechecks

- `apksigner verify --verbose --print-certs`;
- package ID correct;
- versionCode monotone;
- debug flags absent;
- test strings/symbols absent;
- no secrets;
- no ISO/save;
- APK installeert naast igawa-build;
- cold start op AYN Thor;
- bundled mods laden;
- Casual request invariant bewezen;
- SHA-256 gepubliceerd.
