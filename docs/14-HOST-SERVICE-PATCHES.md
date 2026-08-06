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

Per-mod sandbox onder de actieve Dusklight-datafolder, niet in de startup-wiped scratchmap.

Functies:

- read whole file;
- atomic write;
- delete;
- exists;
- list onder één prefix;
- fsync-optie voor kritieke intents;
- quota en pathvalidatie.

Paden zijn relatief; `..`, absolute paden en symlinks buiten sandbox worden geweigerd.

## `SecretStorageService@1`

Functies:

- put bytes;
- get bytes;
- delete;
- exists.

De caller kiest een keynaam, geen pad. Android gebruikt Keystore. Desktop debug gebruikt een private filefallback met duidelijke warning, maar openbare Android-release vereist Keystore.

## `DiscService@1`

Read-only interface naar de actieve logische disc:

```c
struct DiscInfo {
    uint32_t struct_size;
    char game_id[7];
    uint64_t logical_size;
    uint64_t generation;
};
```

Functies:

- `get_info`;
- `read_at(offset, buffer, size)`;
- optioneel `get_source_kind`;
- optioneel background readhandle.

De service geeft geen writefunctie. Een discwissel verhoogt generation. Hashing abort als generation verandert.

## Registratie

Voeg services toe aan de built-in serviceregistry. Schrijf voor iedere service:

- C header in SDK;
- hostimplementatie;
- unit tests;
- mod contract test;
- documentatie in `docs/modding.md` of een lokale patchnotitie.

## Hostpatchbudget

Een patch die rechtstreeks achievement-ID 3934 of `GZ2E01` bevat is fout geplaatst, behalve een testfixture buiten hostproductiecode. De enige game-ID in host mag komen uit runtime discinfo.
