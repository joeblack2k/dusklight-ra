# Beveiliging en credentials

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Formaat van `docs/ra.md`

De parser accepteert exact of case-insensitief:

```text
RetroAchievements user: gebruikersnaam
pass: wachtwoord
```

Extra lege regels en Markdown-koppen mogen worden genegeerd. Ontbrekende, dubbele of lege velden zijn een harde fout. De parser retourneert de waarden in memory en schrijft ze nergens terug.

## Parservereisten

- Maximaal 16 KiB bestandsgrootte.
- UTF-8 zonder noodzakelijke BOM.
- Trim alleen omringende whitespace; verander de inhoud van het wachtwoord niet.
- Log nooit de gevonden waarde of lengte.
- Maak een aparte `CredentialSource`-interface zodat tests placeholders gebruiken.
- Wis tijdelijke buffers best-effort na gebruik.

## Loginflow

1. Lees lokale credentials alleen wanneer geen geldig token aanwezig is.
2. Bouw met `rc_api_init_login_request` een loginrequest.
3. Verstuur via de generieke HTTP-service.
4. Parse de response met `rc_api_process_login_server_response`.
5. Controleer resultaat en case-corrected username.
6. Sla alleen username, display name en token op.
7. Verwijder elk tijdelijk bootstrapbestand.
8. Wis het wachtwoord uit buffers.
9. Gebruik voortaan tokenlogin of tokengebaseerde requests.

## Android Keystore-ontwerp

Maak een Java-helper, bijvoorbeeld `DuskSecretStore`, met:

- een niet-exported API die alleen via JNI bereikbaar is;
- een AES-256-GCM key in provider `AndroidKeyStore`;
- alias per application ID en schema, bijvoorbeeld `dusklight-ra-secrets-v1`;
- random IV per write;
- ciphertext, IV en schema in private appstorage;
- atomische write via tijdelijk bestand en rename;
- delete- en rotatefunctie;
- geen cloud backup voor tokenbestanden.

De native `SecretStorageService` exposeert alleen `put`, `get`, `delete` en `exists`. Bufferownership en lengte zijn expliciet. Callers kunnen nooit een pad kiezen.

## Debug-bootstrap via ADB

Voor een debuggable build mag de agent een one-shot bootstrapbestand via stdin in private appstorage schrijven:

```bash
python3 scripts/render-ra-bootstrap.py docs/ra.md | \
  adb shell "run-as $PACKAGE sh -c 'umask 077; mkdir -p files/bootstrap; cat > files/bootstrap/ra.json'"
```

Regels:

- het JSON komt niet in `/sdcard` of `/data/local/tmp`;
- het commando bevat geen secret in argv;
- de app leest het slechts eenmaal;
- na succesvolle of definitief mislukte verwerking wordt het bestand verwijderd;
- releasebuilds ondersteunen deze bootstrap niet;
- een debug-bootstrap mag geen testmodus activeren en geen achievement awarderen.

## Productielogin

De release krijgt een eenvoudige in-app loginpagina. Wachtwoordinvoer gebruikt masked text, wordt niet gecachet en verdwijnt na login. Logout verwijdert token, accountcache en pending intents pas nadat de gebruiker de actie expliciet heeft gekozen; de lokale achievementmapping zelf blijft behouden.

## Tokenfouten

Bij `invalid credentials` of `invalid token`:

- zet de sessie in `NeedsAuthentication`;
- verstuur geen pending awards;
- verwijder een token alleen wanneer de server expliciet bevestigt dat het ongeldig is;
- behoud pending intents;
- toon een duidelijke lokale status zonder passwordprompt in logcat.

## Crashreporting

Voordat een crashreport of breadcrumb wordt verzonden, redigeert de client:

- request- en responsebody;
- usernames wanneer de eigenaar privacy boven diagnose verkiest;
- token en wachtwoord altijd;
- lokale paden;
- achievementevidence wanneer deze vrije tekst kan bevatten.
