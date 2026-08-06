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

M3D gebruikt `SecretStorageService@1`, geen account- of RA-specifieke opslag. De vaste C-ABI exposeert exact
`get`, owner-aware `free`, `put` en `remove`; er zijn geen `exists`, list, async of callergekozen paden. Keys zijn
1..128 bytes lowercase `[a-z0-9_.-]` zonder leading dot, waarden maximaal 65536 bytes, en de service weigert
legacy uppercase mod-ID's zonder normalisatie. Mod-ID's zijn lowercase `[a-z0-9_]` labels, maximaal 240 bytes totaal
en 64 bytes per label.

`DuskSecretStoreCore` is Android-vrije Java 17-crypto met smalle key- en metadatarepositories. De Android-facade
gebruikt per identiteit een niet-exportable AES-256-key in `AndroidKeyStore`, met alleen
`PURPOSE_ENCRYPT|PURPOSE_DECRYPT`, GCM, `NoPadding`, verplichte gerandomiseerde encryptie en geen user-authentication
of StrongBox-request. De identiteit is exact SHA-256 van het ASCII-v1-domain gevolgd door little-endian lengtes en de
exacte UTF-8 runtime application ID, mod-ID en key. Alias is `dusk.secret.v1.<64 lowercase hex>`; metadata staat als
`<hex>.bin` in private no-backup storage.

Een envelope bevat vaste magic, little-endian versie/algoritme/IV-lengte/ciphertextlengte, 32-byte identity, 12-byte
IV en ciphertext plus 16-byte GCM-tag. De volledige vaste header is AAD. Alle lengtechecks gebeuren voor allocatie;
identityvergelijking is constant-time. Malformed records, tagfouten en trailing bytes zijn `CORRUPT`; committed
metadata met ontbrekende of permanent ongeldige key is `KEY_INVALIDATED`. Een bestaande corrupt of
key-invalidated record blokkeert `put` totdat `remove` expliciet alle metadata-artifacts en daarna de alias verwijdert.
Niet-Android backends geven uitsluitend `UNAVAILABLE`; er bestaat geen desktopfallback.

## Debug-bootstrap via ADB

Alleen de debug source-set bevat `DuskSecretBootstrapCore` en de niet-geexporteerde
`DuskSecretBootstrapProvider`, met authority `${applicationId}.dusklight-secret-bootstrap-v1`. Het frame ligt op
exact `getCacheDir()/dusklight-secret-bootstrap-v1/frame.bin`: magic, little-endian versie/mod/key/valuelengtes en
exacte bytes, zonder trailing data. De parser valideert mod-ID en key opnieuw omdat dit pad native overslaat.

`platforms/android/scripts/bootstrap-secret.py` accepteert uitsluitend gevalideerde package/mod/key-argumenten en
leest de waarde beperkt tot 64 KiB van stdin. Het frame bestaat alleen in memory en gaat via exact
`adb shell run-as <package> sh -c <fixed script>` naar een private `umask 077`-tempfile, `chmod 600` en atomische
rename. Diezelfde vaste script roept daarna de niet-geexporteerde provider via `/system/bin/content` als de run-as UID
aan, accepteert alleen providerresultaat `code=0` en heeft een trap voor de tempfile. Er zijn geen secretbytes in
argv, environment, stdout/stderr, hostbestand, `/sdcard` of `/data/local/tmp`. De provider verwijdert en verifieert
het frame op `OK`, `INVALID_ARGUMENT`, `TOO_LARGE`, `CORRUPT` of `KEY_INVALIDATED`, en bewaart het alleen bij
transient `UNAVAILABLE`/`IO_ERROR` voor retry. Releasebronnen, manifest en DEX bevatten geen bootstrapclass,
authority, frame magic of cachepad.

## Productielogin

**OPEN:** de release heeft nog geen in-app login. M3D bewijst uitsluitend de algemene Keystore-opslaggrens en dat
Release geen debug-bootstrap of desktopfallback bevat. Een toekomstige login moet masked invoer gebruiken, geen
wachtwoord cachen en token/accountcache pas na expliciete logout verwijderen; die productflow valt buiten M3D.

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
