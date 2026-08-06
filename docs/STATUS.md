# Status

## Samenvatting

- Datum/tijd: 2026-08-06, Europe/Amsterdam
- Huidige fase: Phase 0 / M0A - lokale Git- en secretgrens
- Baseline: igawa6 `v1.4.1-ds-2.6`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`
- Eigen commit: lokale M0A-baseline
- Buildstatus: niet gestart
- Device status: geautoriseerde AYN Thor, Android 13, `arm64-v8a`
- RA session teststatus: niet gestart
- Mappingcoverage: niet gestart
- Release readiness: niet beoordeeld

## Afgerond

- Root Git-ignore dekt discimages op iedere diepte, private state, signingmaterialen, buildoutput, private logs, private device captures en de buitenste vendor-clone roots.
- Secret guard weigert staged en tracked gitlinks, verwerkt staged typewijzigingen en controleert archive entries plus gestreamde gedecomprimeerde inhoud zonder waarden of paden te rapporteren.
- Unit-test gebruikt uitsluitend synthetische placeholders en representatieve verboden categorieen, waaronder archives en ongebruikelijke bestandsnamen.

## Bevestigde pins en omgeving

- Dusklight: igawa6 `v1.4.1-ds-2.6` op commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`.
- rcheevos: `v12.4.0`; volledige commit-SHA is nog niet onafhankelijk geverifieerd.
- Host: macOS arm64 met JDK 17, CMake, Python, Clang en ADB beschikbaar.
- Standalone Ninja ontbreekt.
- `docs/ra.md` ontbreekt en blijft local-only.

## Openstaande gates

- Vendorbronnen, rcheevos-bron en builds zijn nog niet opgehaald of uitgevoerd.
- Compressed CISO/RVZ-media vereisen later logische NOD-toegang; er is geen media-inhoud geinspecteerd.
- Geen ADB-, APK- of apparaatmutatie binnen M0A.

## Securitystatus

- `ra.md` ignored: bevestigd door Git-ignore-regel; bestand ontbreekt.
- ISO ignored: regels dekken ISO, CISO en RVZ op iedere diepte.
- Secret scan: M0A scanner en synthetische regressietest aanwezig.
- Token storage: nog niet geimplementeerd; gepland voor Android Keystore.
- Production test flags absent: nog geen bron of build aanwezig.

## Artifactindex

- APK: geen.
- Mods: geen.
- Reports: geen.
- Checksums: geen.
- Device captures: geen.

## Materiele keuze

- M0A gebruikt alleen Git en standaard aanwezige command-line tools; geen hook, CI-configuratie, clone of dependency is toegevoegd omdat die buiten de begrensde mijlpaal vallen.
