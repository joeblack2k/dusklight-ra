# Minimale hostservicepatches

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Doel

Voeg alleen infrastructuur toe die niet specifiek is voor RetroAchievements of Twilight Princess. Hierdoor blijft de patchstack klein en upstreambaar.

## `HttpService@1`

### Vereisten

- HTTPS GET en POST;
- arbitrary headers met begrensde aantallen en lengtes;
- bytebody;
- connect/read/total timeout;
- maximum responsebody;
- statuscode en responseheaders;
- async callback;
- cancelhandle;
- callback op game thread of expliciet gedocumenteerde workerthread;
- redirectbeleid: alleen HTTPS in productie;
- geen logging van body of Authorization.

### Ontwerp

```c
#define HTTP_SERVICE_ID "dev.twilitrealm.dusklight.http"
#define HTTP_SERVICE_MAJOR 1u
#define HTTP_SERVICE_MINOR 0u

typedef enum HttpMethod {
    HTTP_METHOD_GET = 0,
    HTTP_METHOD_POST = 1
} HttpMethod;

typedef struct HttpRequestDesc {
    uint32_t struct_size;
    HttpMethod method;
    const char* url;
    const HttpHeader* headers;
    size_t header_count;
    const uint8_t* body;
    size_t body_size;
    uint32_t timeout_ms;
    size_t max_response_bytes;
} HttpRequestDesc;
```

De service kopieert requestdata vóór return.

### Androidimplementatie

Breid `DuskHttpClient` uit met een generieke `request`-methode. Stel bij POST:

```java
connection.setRequestMethod("POST");
connection.setDoOutput(true);
connection.setFixedLengthStreamingMode(body.length);
try (OutputStream out = connection.getOutputStream()) {
    out.write(body);
}
```

Behoud bestaande bodylimiet, timeout, HTTPS-check en redirectcontrole. Verwijder gevoelige headers uit Java-logging.

## `PersistentStorageService@1`

Status: gerealiseerd in M3C op `e07b33ffe50ab00031ccd6788b2de66539466857`. Dit vervangt de eerdere schets met
`exists`, `list` en een fsync-optie.

Per-mod durable namespace onder de actieve Dusklight-datafolder:
`ConfigPath/mod_storage/<portable mod id>`. Dit is service-namespace-isolatie, geen OS-sandbox tegen native code in
hetzelfde proces. De startup-wiped `HostService::mod_dir` blijft uitsluitend scratchruimte.

Vaste `PersistentStorageService@1`-tabel:

- read whole file;
- owner-aware free;
- atomic write;
- remove.

Geen list/exists/async/handles/herstel-API/fsync-keuze. `ResourceBuffer` volgt ResourceService: een leeg bestand is
`NULL`/0, wrong-owner free laat de buffer intact en detach reclaimt lekkende buffers. De tabel gebruikt precies één
succesresultaat `OK`, gevolgd door `NOT_FOUND`, `INVALID_ARGUMENT`, `TOO_LARGE`, `QUOTA_EXCEEDED`, `CORRUPT` en
`IO_ERROR`.

De service accepteert alleen portable lowercase puntgescheiden mod-ID-labels en portable ASCII-paden met
`[a-z0-9_.-]`-segmenten. Alle traversal-, drive-, UNC-, backslash-, colon-, leading-dot-, trailing-dot/space- en
Windows-device-aliaspaden worden geweigerd voor filesystemwerk. Limieten: pad 240 bytes, segment 64 bytes, waarde
2 MiB, per mod 16 MiB en 256 logische bestanden.

Read/remove maken geen missende parentdirectories aan. De service loopt modroot en bestaande relatieve parents
no-follow af; write accepteert quota voor er directories ontstaan en controleert de parent nogmaals voor de replacement.
De mutex beperkt alleen service-lokale races; direct native filesystemwerk buiten die mutex valt buiten die TOCTOU-grens.

Iedere waarde is een vaste versioned envelope met little-endian lengte en FNV-1a-64-corruptiedetectie. Per logische
waarde bestaan verborgen temp- en backup-sidecars. Onder één globale mutex wint een valide target; anders promoveert
eerst backup en daarna temp. Schrijven gebruikt no-follow/exclusive temp, file sync, vervanging en metadata-sync;
remove verwijdert ook alle sidecars zodat herstel geen oude waarde kan terugbrengen. POSIX/Android gebruiken
`O_NOFOLLOW` en directory sync. macOS probeert `F_FULLFSYNC` en valt alleen terug voor unsupported operations.
Windows gebruikt reparse-point-checks, `FlushFileBuffers`, `ReplaceFileW` of eerste `MoveFileExW` met
`MOVEFILE_WRITE_THROUGH`; replacementmetadata is daar best effort.

## `SecretStorageService@1`

Status: gerealiseerd in M3D. Dit vervangt de eerdere schets met `delete`, `exists` en desktopfallback.

Vaste tabelvolgorde: `get(ctx,key,ResourceBuffer*)`, owner-aware `free(ctx,buffer)`,
`put(ctx,key,const void*,size_t)`, `remove(ctx,key)`. Resultcodes zijn in ABI-volgorde `OK`, `NOT_FOUND`,
`INVALID_ARGUMENT`, `TOO_LARGE`, `UNAVAILABLE`, `CORRUPT`, `KEY_INVALIDATED`, `IO_ERROR`. Keys zijn 1..128
lowercase ASCII `[a-z0-9_.-]` zonder leading dot; waarden zijn maximaal 64 KiB. De service accepteert alleen
lowercase puntgescheiden mod-ID-labels `[a-z0-9_]`, maximaal 240 bytes totaal en 64 bytes per label, en normaliseert
nooit legacy uppercase. Lege values lezen als `NULL`/0. Iedere get/failure leegt `out_buffer` zonder een oude buffer
te free-en; caller freet eerst. Returned buffers zijn owner-bound en worden bij free en detach best effort gewist.

Android gebruikt alleen per-identity nonexportable AES-256-GCM AndroidKeyStore-keys. Identiteit en alias komen uit
de exact length-prefixed runtime application ID, mod-ID en key onder het vaste v1-domain. Private no-backup metadata
gebruikt een begrensde, volledig geauthenticeerde envelope met 12-byte provider-IV en 128-bit tag. De group is
base/`.new`/legacy `.bak`: `AtomicFile.openRead` herstelt aanwezige legacy `.bak` vóór de bounded read, base wint
over stale `.new` en `.new` alleen is uncommitted cleanup. Non-regular artifacts weigeren fail-closed.
Corrupt/key-invalidated evidence wordt door get niet verwijderd en blokkeert put tot expliciete remove. Remove
verwijdert en verifieert eerst alle metadata-artifacts, daarna de alias; mislukte aliasdelete laat een herstelbare
orphan achter. Dit is bron- en compilebewijs; Android-runtime recovery blijft een open fysieke gate. Niet-Android
retourneert uitsluitend `UNAVAILABLE`, zonder filesystemfallback.

## `DiscService@1`

Status: gerealiseerd in M3E.

De vaste v1-tabel is `get_info(ctx, DiscInfo*)` en
`read_at(ctx, expected_generation, offset, buffer, size)`. `DiscInfo` bevat alleen `struct_size`, zes raw
game-ID-bytes plus NUL, `logical_size` en een nonzero `generation`. De adapter leegt een geldig v1-outputobject vóór
context- en backendvalidatie, behoudt alleen `struct_size`, en mapt Aurora-resultaten één-op-één naar
`DISC_OK`, `DISC_UNAVAILABLE`, `DISC_INVALID_ARGUMENT`, `DISC_OUT_OF_RANGE`, `DISC_GENERATION_CHANGED` en
`DISC_IO_ERROR`.

Aurora bezit precies één actieve NOD-disc. De globale lifecycle, absolute seek/read en generatieovergang vallen onder
één private mutex; worker-, low-DVD- en API-callbacks lopen na unlock. Open/close stoppen eerst de worker. Elke
succesvolle empty-to-disc of A-to-B overgang verhoogt de generatie eenmaal, evenals close van een actieve disc en een
mislukte replacement die een actieve disc verwijderde. Bij `uint64_t`-uitputting sluit Aurora fail-closed. Per-file
NOD- en overlayhandles houden hun bestaande route en nemen deze globale lock niet.

De ABI exposeert geen pad, container/source-kind, write-operatie, tweede handle, async- of background-readhandle.
Hashingconsumenten gebruiken alleen exact `read_at` en verwerpen een stale generation.

## Registratie

Voeg services toe aan de built-in serviceregistry. Schrijf voor iedere service:

- C header in SDK;
- hostimplementatie;
- unit tests;
- mod contract test;
- documentatie in `docs/modding.md` of een lokale patchnotitie.

## Hostpatchbudget

Een patch die rechtstreeks achievement-ID 3934 of `GZ2E01` bevat is fout geplaatst, behalve een testfixture buiten hostproductiecode. De enige game-ID in host mag komen uit runtime discinfo.
