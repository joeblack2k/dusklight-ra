# Decision log

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Vooraf genomen beslissingen

### D-001 — Casual only

Status: definitief.

Spectator en Hardcore worden niet geïmplementeerd. Iedere relevante request heeft `hardcore=0`. Er komt geen mode switch.

### D-002 — Semantische feitdetectie

Status: definitief.

De client bewijst achievementfeiten via native toestand, events en attempts. Geen 24 MiB GameCube RAM-shadow.

### D-003 — Twee mods en minimale hostpatch

Status: definitief.

`ra-core.dusk` bevat protocol/session/queue. `tp-gz2e01-ra.dusk` bevat TP-regels. Host bevat alleen generieke services.

### D-004 — Alleen GameCube USA base hash

Status: definitief voor release 1.

`GZ2E01` plus officiële base hash. Geen PAL/Japan/Wii/bonuspatched hash.

### D-005 — Directe openbare rapi-aanroepen

Status: definitief uitgangspunt.

Gebruik publieke `rc_api_*` builders/parsers voor login, catalogus, session, ping en award. Fork geen private `rc_client_award_achievement`.

### D-006 — Geen synthetische live awards

Status: definitief.

Mocks en fact replay voor synthetische tests. Echte serveraward alleen na echte gameplay.

### D-007 — Definitionrevision gate

Status: definitief.

Mapping is alleen live bij overeenkomstige serverdefinitionhash.

### D-008 — Durable intent vóór transport

Status: definitief.

Een fact wordt eerst atomisch opgeslagen. Pas daarna kan een awardrequest worden gestart.

### D-009 — Eigen Android package-ID

Status: aanbevolen standaard.

Voorkomt signerconflict en destructieve uninstall van igawa-installatie.

### D-010 — Leaderboards uit release 1

Status: definitief scopebesluit.

Catalogiseren is toegestaan; submitten vereist later een afzonderlijk ontwerp.

### D-011 — Logische disc-hashgrens

Status: accepted.

Context: rcheevos verwacht een file-reader met callbacks zonder `userdata` op `open`, terwijl GameCube-media via NOD als logische bytes uit ISO, CISO en RVZ moet worden gelezen.

Beslissing: `LogicalDiscView` bevat uitsluitend context, logische grootte en exact `read_at`. De GameCube-adapter initialiseert een eigen rcheevos-iterator, installeert daarop de vijf file callbacks en gebruikt scoped `thread_local` invocation context. Fouten bij open/seek/read blijven sticky; de callback vult een mislukte read met nul zodat rcheevos niet op ongedefinieerde bytes doorparset, en accepteert daarna nooit de hash.

Alternatieven: globale/deprecated rcheevos filereadercallbacks, padgebaseerde directe IO, of een afgeleide GameCube-hashimplementatie.

Gevolgen: NOD blijft een CLI/containeradapterdetail; runtime kan later dezelfde grens via `DiscService` invullen. De hosttool bouwt NOD met zijn statische compressiefeatures om offline te linken zonder lokale `libzstd`. `--input-path-file` opent alleen een exact mode-`0600` regulier bestand met `O_NOFOLLOW`, leest maximaal 4096 bytes zonder scheidingsteken en houdt optie-aanwezigheid los van inhoudsgeldigheid bij.

Tests/migratie: synthetische gefragmenteerde/exacte reads en seek/read/EOF-fouten; CLI-exits en private-padvalidatie; selector-probes via tijdelijke private bestanden; CISO- en RVZ-eindcontrole via de CLI. De online `cargo fetch --locked` plus offline hostbuild wordt met een verse geisoleerde Cargo-cache getest.

Supersedes: none.

### D-012 — Catalogustool zonder award-objectcode

Status: accepted.

Context: de hosttool heeft alleen login en `fetch_game_sets` nodig, terwijl de normale rcheevos protocolbronnen ook session-, unlock-, ping-, award- en leaderboard-submitfuncties bevatten.

Beslissing: `ra-catalog` bouwt de gepinde publieke rcheevos-bronnen met function/data sections en platform dead-strip. De productie-binary exposeert geen argumenten en bevat uitsluitend login2 en achievementsets voor Game ID 3934. Een buildcheck controleert met `nm` en `strings` dat start-session, fetch-unlocks, ping, award en leaderboard-submit niet aanwezig zijn. Definition SHA-256 gebruikt de exacte UTF-8 bytes die de publieke rcheevos JSON-parser na unescaping oplevert, tot de eerste NUL, zonder trimmen of normaliseren.

Alternatieven: alle rcheevos protocolbronnen handmatig slicen, een private rcheevos-fork, of hashes berekenen op de geescape-te JSON-tekst.

Gevolgen: geen award/session/ping-codepad kan via deze tool worden bereikt. Als een toekomstige pinned build de audit niet meer haalt, is eerst SHA-256-verificatie van die bron nodig voordat een exact marker-begrensde login/fetch-slice wordt toegevoegd.

Tests/migratie: synthetische requestserialisatie, responseownership, UTF-8/hashvectoren, deterministische rendering en binary-audit.

Supersedes: none.

### D-013 — Offline HttpService-contract vóór transport

Status: accepted.

Context: M3A heeft een versioned generieke hostservice nodig voor latere mod-consumenten, terwijl de live catalogusgate open blijft en bestaande Dusklight HTTP-backends buiten scope zijn.

Beslissing: `HttpService@1` definieert uitsluitend de bounded C-ABI en lifecycle voor HTTPS GET/POST. De host deep-copiet requestdata, verwerkt werk op één worker, levert de enige completion op de game-thread frame-boundary en verwijdert callerwerk zonder callback bij mod detach. De ingebouwde executor doet geen DNS of netwerk en voltooit via het gewone asynchrone pad met `HTTP_RESULT_UNAVAILABLE`.

Alternatieven: een bestaande live HTTP-backend hergebruiken, redirects of transportgedrag alvast definiëren, of een test-only directe callback uitvoeren.

Gevolgen: de service is offline bewijsbaar zonder credentials of device en houdt live transport als een afzonderlijke volgende gate. De volledige gekoppelde gamebinary bevat al `GZ2E01` ISO/assetstrings uit de accepted baseline; M3A capability-audits scannen daarom de volledige M3A-diff, nieuwe HTTP-objecten en testartefacten, terwijl die baseline-inhoud expliciet geen M3A capabilitybewijs is.

Tests/migratie: standalone CMake/CTest met C-ABI compile-unit, expliciete ASCII header-token/folding- en active-shutdown-join-lifecycletests; offline Android ARM64 targetbuild; diff/object/test textual capability scan.

Supersedes: none.

### D-014 — M3B HttpService transportbinding

Status: accepted.

Context: M3A had de stabiele `HttpService@1` C-ABI, lifecycle en enkele worker al vastgelegd maar beëindigde iedere request offline als unavailable.

Beslissing: M3B bindt de standaardexecutor aan de bestaande synchrone Dusklight-transportlaag zonder C-ABI-, worker- of lifecyclewijziging. GET blijft source-compatible; de interne request draagt methode en bytebody. De publieke service accepteert alleen zichtbare ASCII-URLbytes en HTAB/printbare ASCII headerwaarden. Iedere backend hanteert HTTPS-only targets, maximaal vijf redirects onder één deadline, uitsluitend POST-conversie op 301/302/303, methode/bodybehoud op 307/308 en cross-origin credentialstripping. WinHTTP ververst operationele time-outs op de request-handle. Responses worden tijdens ontvangst begrensd en de kern wist elke foutpayload.

Alternatieven: een tweede async transportlaag, een productie-factory, platformonafhankelijke sockets of een ABI-minorbump.

Gevolgen: mods krijgen transportuitkomst via de bestaande M3A completionroute; non-2xx HTTP-statussen blijven geldige transportuitkomsten. Android `HttpURLConnection` blijft niet onderbreekbaar tijdens een call, waardoor cancellation pas na de begrensde call als canceled completion zichtbaar wordt.

Tests/migratie: default/Debug/Release hostservices CTest met fake native en Java HTTPS-transport, inclusief URL/header-bytegrenzen en redirected GET-contentheaders, macOS NSURLSession/libcurl gerichte compile, offline Android ARM64 native build en Debug-APK. WinHTTP is bron-geaudit; er was op de macOS-host geen Windows cross-compiler of runtime.

Supersedes: D-013's offline-executorbeslissing, niet de v1 C-ABI of lifecycle.

### D-015 — M3C PersistentStorageService@1

Status: accepted; corrected M3C pin `e07b33ffe50ab00031ccd6788b2de66539466857`.

Context: code mods hadden alleen een startup-wiped `HostService::mod_dir`, terwijl durable generieke moddata een
bounded, recoverybare hostgrens nodig heeft zonder de HostService- of loader-ABI te verbreden.

Beslissing: `PersistentStorageService@1` biedt uitsluitend synchrone `read`, owner-aware `free`, `write` en `remove`.
De service gebruikt `ConfigPath/mod_storage/<portable mod id>`, een 2 MiB envelope met versie/little-endian lengte en
FNV-1a-64-corruptiedetectie, vaste verborgen temp/backup-sidecars, één globale mutex en quota van 16 MiB/256 logische
bestanden. Geldig target wint recovery, daarna backup en temp. Paden en mod-ID's hebben een service-lokale portable
grammar met lowercase usersegmenten; symlinks/reparse points worden geweigerd. Read/remove maken geen parents aan en
write doet quota-accounting voor parentcreatie en hercontrole voor replacement. Dit is namespace-isolatie voor
servicegebruik, geen OS-sandbox voor native code.

Alternatieven: `mod_dir` durable maken, de loader-ID-validator verbreden, list/exists/handles toevoegen, een index
toevoegen of een fsync-keuze exporteren.

Gevolgen: bestaande HostService-, loader- en HTTP-ABI blijven onaangeraakt. De quota-scan herstelt en telt alle
logische groepen onder de modroot; de O(n)-scan is bewust begrensd op 256 bestanden. Windows replacementmetadata blijft
best effort na de platformprimitive.

Tests/migratie: standalone C-table roundtrip plus default/Debug/Release CTest dekken ABI, validation, namespace,
symlink, quota, owner/detach, concurrentie, crashsidecars, corruptieprioriteit en remove-non-resurrection. Android
ARM64 native bouwt de productieobjecten uit bestaande cache.

Supersedes: de PersistentStorageService-schets in `docs/14-HOST-SERVICE-PATCHES.md` met exists/list/fsync-optie.

### D-016 — M3D SecretStorageService@1

Status: accepted.

Context: hostmods hadden bounded durable storage, maar geen generieke grens voor kleine secrets zonder
callercontrolled filepaths, accountlogica of een onveilig desktopfallbackpad.

Beslissing: M3D voegt een vierfunctie-ABI toe met exact `get/free/put/remove`, owner-aware gewiste
`ResourceBuffer`-allocaties en een thin native core die alleen Android aan een Java Keystore-facade bindt. De
Android-vrije crypto core berekent SHA-256 over fixed-domain plus drie exact little-endian length-prefixed bytevelden,
gebruikt één per-identity AES-256-GCM AndroidKeyStore-key en valideert een volledig AAD-authenticated envelope.
Metadata is private no-backup AtomicFile base/`.new`/`.bak`; de state-machine bewaart corrupt en
key-invalidated evidence totdat remove ze expliciet verwijdert. Alle niet-Android calls zijn `UNAVAILABLE`.

Alternatieven: `exists` of list toevoegen, KeyStore-aliasen met raw callerinput maken, desktopfilefallback,
callerchosen paths, account/RA-specialisatie of bootstrapcode in main/release sources.

Gevolgen: HostService-, loader- en HTTP-ABI blijven onaangeraakt. Debug-only bootstrapcode zit uitsluitend onder
`app/src/debug`; Release bevat geen provider, parser, authority, frame magic of cachepad. M3D levert geen in-app
login en geen device-Keystorebewijs.

Tests/migratie: C-table/native core tests, JCE fake-repository tests, debug frame parser, fake-ADB stdin/provider
trigger regression, default/Debug/Release standalone hostservices CTest, cached Android ARM64 native compile en
offline Gradle manifest/DEX inspection. De fake metadatarepository test state outcomes; `AtomicFile` backup/new
recovery heeft alleen Android bron-/compile-audit en geen runtimedevicebewijs.

Supersedes: de SecretStorageService-schets in `docs/03-SECURITY-AND-CREDENTIALS.md` en
`docs/14-HOST-SERVICE-PATCHES.md` met `exists`/desktopfallback.

### D-017 — M3E single logical-disc service

Status: accepted.

Context: latere offline hashconsumenten hebben exact logical-disc bytes nodig zonder een pad opnieuw te openen of een
tweede NOD-handle te bezitten.

Beslissing: `DiscService@1` biedt alleen versioned `get_info` en exact generation-bound `read_at`. Aurora serialiseert
de actieve global-disc lifecycle en absolute I/O met één mutex, maar voltooit geen overlay-, per-file- of DVD-callback
onder die mutex. De generation is de enige invalidatiegrens bij discwissel.

Alternatieven: bronpad/source-kind exposen, tweede handles openen, async/background-leesobjecten of een
RetroAchievements-specifieke interface.

Gevolgen: de service is container-agnostisch en read-only; stale consumers krijgen `GENERATION_CHANGED` in plaats van
bytes van een andere disc. Door de globale lock blijven gelijktijdige absolute reads ongescheurd.

Tests/migratie: echte host-C-table contracttest en Aurora-disc tests voor boundaries, transitions, concurrency en
callback-herintrede; geen device, account- of netwerkactie.

Supersedes: de DiscService-schets in `docs/14-HOST-SERVICE-PATCHES.md`.

### D-018 — M4D standalone account-state boundary

Status: implemented.

Context: de offline RA-core heeft later een begrensd accountrecord nodig, maar de shipping
`ra-core.dusk`-runtime en zijn bestaande HostService@2/DiscService@1-importgrens mogen niet
veranderen.

Beslissing: M4D bouwt alleen de host- en Android-compileerbare static library
`ra_core_account_state`. Zij gebruikt exact `SecretStorageService@1` via de bestaande contextgebonden
ABI, één vaste `account.v1`-recordvorm en creator-thread-only synchronie. Het record heeft geen heap-
owned accountvelden, checksum, JSON, generatie of automatische opruimactie bij corruptie,
key-invalidatie, auth-/I/O-fout of shutdown. Een geslaagde get-buffer wordt éénmaal owner-aware
vrijgegeven, ook bij malformed plaintext; een mislukte get-buffer wordt nooit vrijgegeven.

Alternatieven: de storage-service in `ra-core.dusk` importeren, accountvelden aan een publieke ABI
toevoegen, JSON/checksums/generaties gebruiken, een desktopfallback toevoegen of herstel direct met
remove uitvoeren.

Gevolgen: package imports, de vijf lifecycle-exporten en de shipping-librarybytes blijven onveranderd.
De testfake heeft een begrensde in-memory slot en is niet aan productie gelinkt. De service-ABI
ontleent mod-identiteit aan `ModContext`; de vaste RA-core-identiteit vereist daarom geen nieuwe
parameter of ABI.

Tests/migratie: host Default/Debug/Release, ASan+UBSan, TSan, C-table ownership/deep-copy/wipe,
schema/corruptie/resultmap/thread/shutdown-regressies en Android ARM64 package-only compile. Exacte
full-string package-markercontrole voorkomt een onbedoelde account- of SecretStorage-linkage; een
case-insensitive substringscan is geen geldige gate omdat de onveranderde Android shipping-library
generieke inherited fragments bevat.

Supersedes: none.

### D-019 — M4E standalone offline catalog-state boundary

Status: implemented.

Context: de offline RA-core heeft een begrensde, getypeerde catalogussnapshot voor Game ID 3934
nodig, terwijl catalogusfetch, account/session/runtime-wiring en de shipping `ra-core.dusk`-
importgrens buiten deze milestone blijven.

Beslissing: M4E bouwt alleen de standalone static library `ra_core_catalog_state` boven
`PersistentStorageService@1.0`. Zij bewaart één handmatig little-endian v1-record onder
`catalog/game-3934.v1`, met vaste GameCube-/game-identiteit, begrensde strings en aantallen,
exacte definition-bytes en een vaste 32-byte definition-digest. Achievement- en leaderboard-ID's
delen één globale item-ID-namespace over alle sets. Candidate sets worden voor write
gecanoniseerd op type en ID en hun achievements/leaderboards op ID; decode accepteert uitsluitend
die canonieke vorm. Alle sets blijven data, terwijl `view` de exact ene core-set met minstens één
achievement als actieve core aanwijst.

Alternatieven: JSON, packed structs, checksum/sidecarrecords, rcheevos-parser- of
transportkoppeling, eigen SHA-implementatie, runtime-import/wiring of herstel door automatische
remove.

Gevolgen: een mislukte load/store/remove bewaart de huidige RAM-state en, behoudens een geslaagde
host-write/remove, het duurzame record. Een geslaagde read-buffer wordt ook bij malformed data of
allocatiefout exact eenmaal owner-aware vrijgegeven; decoderfouten verwijderen niets. Definitions
zijn nonempty, NUL-vrije opaque bytes en worden niet als UTF-8 genormaliseerd; menselijke tekst
blijft strict UTF-8 zonder NUL en URLs zijn leeg of beginnen exact met lowercase `https://`.
Allocatiefouten worden aan de publieke `noexcept`-grens `IoError`.

Tests/migratie: exacte golden bytes, roundtrip/canonieke volgorde, alle schema-, enum-, count-,
string-, URL-, UTF-8-, NUL-, overflow-, truncatie-, ownership-, resultmap-, preservatie-, ABI-,
thread- en shutdowngrenzen; host Default/Debug/Release, ASan+UBSan, TSan en Android ARM64
package-only compile. De shipping package blijft byte-identiek en bevat geen catalog-state- of
PersistentStorage-capability.

Supersedes: none.

### D-020 — M4F1 offline catalog protocol boundary

Status: implemented.

Context: M4E levert een begrensde `CatalogSnapshot`, maar de volgende stap moet de publieke
`fetch_game_sets`-parser gebruiken zonder transport, cache, runtime-wiring of shipping-import te
introduceren. De parser normaliseert onbekende set- en achievement-enums, terwijl responsevelden
slechts geleend blijven tot destroy.

Beslissing: M4F1 bouwt een zelfstandige adapter voor uitsluitend Game ID 3934 en een tokenaccount.
Zij bouwt en valideert exact de vierdelige `r=achievementsets` form-data, voert geen HTTP uit en
accepteert alleen niet-lege 2xx-bodies tot 1 MiB. Een gedeelde volledige JSON-preflight verwerpt
onbekende settypes, categorieen, achievementtypes, ge-escapete objectlidnamen, NUL-escapes en
te diepe input voordat de
pinned publieke rcheevos-parser draait. De adapter deep-copiet alle geleende responsevelden naar
M4E `CatalogSnapshot`; definitions zijn exact geunescaped en NUL-vrij. Een dependencyvrije
C++17 SHA-256 implementeert definitiondigests voor tool en adapter. Een standalone mapping gate
beperkt input tot 4096 mappings en rapporteert alleen core-achievements als matched/changed;
duplicates, missende IDs en non-core IDs krijgen afzonderlijke statuses.

Alternatieven: HTTP of `HttpService` direct uitvoeren, request/form-data zelf serialiseren,
enum-normalisatie van rcheevos vertrouwen, CommonCrypto in de gedeelde runtime gebruiken,
geleende parservelden bewaren, de gate in `ra-core.dusk` linken of een private testfriend voor
registry-uitputting behouden.

Gevolgen: M4F1 bevat protocolcontract- en parserbewijs, geen netwerkactie, credentials, cache,
orchestrator, provider-ABI, runtime-wiring, devicewerk of shipping-linkage. De bestaande
shipping package blijft byte-identiek; de token-exhaustiontest gebruikt een kleine inline monotone
helper met een lokale teller in plaats van een private productie-testhook.

Tests/migratie: synthetische request-, raw-enum-, NUL-, size-, deep-copy-, SHA-, mapping- en
token-overflowtests; Default/Debug/Release host CTest, ASan+UBSan/TSan protocoltest, Android
ARM64 package-only compile en package hash/export/import/duplicate-entry checks.

Supersedes: none.

### D-021 — M4F2 network-first offline session orchestration

Status: implemented.

Context: M4F1 kan een begrensde catalogusresponse parsen en M4D/M4E bewaren lokaal account- en
catalogusstate, maar geen van deze standalone libraries bepaalt de sessievolgorde of het
fallbackbeleid.

Beslissing: M4F2 voegt alleen de standalone `SessionOrchestrator` toe. Een geldige Game ID
3934/hash/mappingconfiguratie leest het account, bouwt de bestaande exacte
`fetch_game_sets`-request en probeert altijd eerst netwerktransport. Een verse catalogus bestaat
uitsluitend uit de eerste actuele 2xx-response die parser, mappinggate en cataloguswrite doorloopt.
De persistente catalogus is nooit vers en gebruikt geen klok-, TTL- of ageheuristiek. Alleen de
actuele `Unavailable` of `Timeout`-uitkomst kan naar `OfflineActive` vallen, uitsluitend na een
succesvolle load/view/gate van deze begin-aanroep met niet-lege mappings die allemaal `Matched`
zijn. Die fallback start geen session en houdt awards inactief. Iedere response met een niet-2xx,
lege, te grote of malformed body, een parse/gate/storefout, malformed completion of cancel
blokkeert zonder automatische cacheverwijdering.

Alternatieven: een persistente catalogus als vers behandelen, TTL toevoegen, na een ambigue
serverresponse offline doorgaan, de transportcallback of `HttpService` al aansluiten, of de
orchestrator in `ra-core.dusk` linken.

Gevolgen: alleen `post_catalog_completion` mag vanaf een workerthread werken; die methode
accepteert exact een begrensde completion voor de actieve generatie en kopieert pas na
statevalidatie. Creator-thread `pump` verwerkt catalogus of reeds geposte start-session
completions. Invalidate en shutdown sluiten de inbox voor oude posts en verhogen daarna via
`SessionCore` de generatie. `SessionCore` krijgt uitsluitend de creator-thread-only
`activate_offline_catalog` en `block_catalog`-transities. M4F3 blijft eigenaar van echte
transportcallback-lifetime, runtime/shipping wiring en imports.

Tests/migratie: standalone assert-test met bestaande SecretStorage- en PersistentStorage-fakes
voor verse active-flow, disabled mappingstatuses, blockgevallen, timeout/unavailable-fallback,
cacheweigeringen, account/configuratie, completion-generation/lifecycle en post-races. Default,
Debug en Release host CTest, ASan+UBSan/TSan, Android ARM64 package-only build en
shipping-byte/import/export-controles blijven vereist.

Supersedes: none.

## Format voor nieuwe beslissingen

### D-022 — M4F3 offline session runtime wiring

Status: implemented.

M4F3 wires the accepted offline account/catalog/protocol/orchestrator pieces into shipping
`ra-core.dusk` with exact HostService@2, DiscService@1, HttpService@1 minor 1,
PersistentStorageService@1, and SecretStorageService@1 imports. A dedicated generation-bound
catalog transport is paired with the accepted start-session transport. Registration is
transactional and creator-thread pump owns transitions. HTTP timeout is a distinct ABI result.

Integrated Dusklight commit: `c2d45a57eb8e0cda03f0c0a9cce44df67622b42f`
(tree `60444ae4810273b01f6cb324c3bd3d091148927b`); byte-identical build clone:
`da2bc8a7e54d251d77162e1d4886c37af3a83fcd`.

```text
ID:
Titel:
Datum:
Status: proposed / accepted / superseded / rejected
Context:
Beslissing:
Alternatieven:
Gevolgen:
Tests/migratie:
Supersedes:
```

De agent voegt beslissingen toe wanneer een keuze architectuur, veiligheid, protocolsemantiek of updatecompatibiliteit beïnvloedt. Kleine implementatiedetails horen in commits, niet in dit log.

### D-023 — M5A durable generic intent store

Status: implemented.

M5A voegt uitsluitend de standalone `IntentStore` static library toe. De store gebruikt
`PersistentStorageService@1` onder
`intents/<64 lowercase hex account digest>/<decimal game id>-<32 lowercase hex game hash>.v1`,
bevat geen username/token en bewaart alleen state `Durable`. Identiteit, vaste little-endian
schema v1, payload-SHA-256, UTF-8/evidence-, count- en opslaggrenzen worden fail-closed
gevalideerd. RAM en generatie worden pas na een geslaagde atomic service-write gewijzigd.

De store blijft buiten `ra-core.dusk`: er is geen provider, publieke award-ABI, HTTP,
scheduler, retry, reconciliation, live catalogus of runtime/shipping wiring toegevoegd.
De bestaande storage fake accepteert naast het cataloguspad een expliciet testpad.

Tests/migratie: deterministische roundtrip/reload, write-before-commit, duplicate- en
corruptiegrenzen, storage-resultaatmapping, 256-intentlimiet en thread/lifecyclechecks; frisse
Default/Debug/Release CTest 8/8, gerichte ASan+UBSan/TSan en Android ARM64 standalone build.
De Release shipping-binary blijft byte-identiek aan M4F3.

De correctie maakt identity fixed-size/no-throw, bouwt kandidaat-RAM en bytes volledig vóór
de write, valideert generation == count, weigert generation overflow, maakt ResourceBuffer
cleanup exception-safe en onderscheidt achievement- en fingerprintconflicten. De ene test
executable dekt daarnaast invalid UTF-8/revision/evidence, 256/257 count, corruptie,
service/threadgrenzen en buffer wipe.

De finale path-correctie neemt accountdigest, game-ID en gamehash op in de portable storagekey.
Daardoor delen twee game-identiteiten van hetzelfde account geen logical file; de payload herhaalt
de volledige identiteit als collision defense. De regressietest assert verschillende paden en
schrijft/herlaadt voor beide identiteiten exact het eigen record.

### D-024 — M5C hergebruik DUSKINT state-byte

Status: implemented.

M5C hergebruikt de bestaande per-record state-byte van DUSKINT v1. De stabiele
waarden zijn `Queued=0`, `Confirmed=1` en `BlockedDefinitionChanged=2`; daarmee
blijven M5B-records direct leesbaar en blijft het header-, checksum- en
recordformaat ongewijzigd. Er is geen retry-, timestamp-, counter-, InFlight- of
extra opslagveld toegevoegd.

### D-025 — M5E standalone offline award protocol

M5E houdt award-requestbouw en responseclassificatie in een nieuwe, niet-gekoppelde
`ra_core_award_protocol` library. De library hergebruikt `OwnedRequest` en de
bestaande pinned `rcheevos_catalog_protocol` runtimebron, maar wordt niet gelinkt
aan `ra-core`, RuntimeCore, transport, provider of package. De form- en
responsegrenzen zijn fail-closed; er is geen awardtransport, leaderboard,
`IntentStore`-mutatie, netwerk- of devicebewijs.
## D-026: Keep award transport isolated

M5F adds `AwardTransport` as a standalone bridge over the documented `HttpService` ABI. It links only through the award protocol target and is intentionally excluded from `ra-core`, runtime orchestration, intent storage, retry/scheduler behavior, and UI. Accepted synchronous submission failures return `false` without a completion; accepted HTTP callbacks produce exactly one copied completion, while invalidation and destruction cancel and discard late callbacks.

Status: accepted. Primary host, sanitizer, offline Android and binary-isolation
checks passed; fresh Luna Max review returned `VERDICT: SHIP`. Device, network,
runtime wiring and the user's normal-gameplay acceptance remain later gates.

## D-027: Bounded M5G award scheduler

M5G keeps scheduling standalone and creator-thread-owned. `IntentStore::confirm_durable`
reuses the existing DUSKINT snapshot format and generation, changing exactly one
matching `Queued` record only after a successful write. `AwardScheduler` scans the
already reconciled durable vector in order, uses a bounded linear attempted list,
allows one in-flight transport request, and consumes copied callbacks only from
`pump()`. Success confirmation failure blocks the fresh generation; all other
outcomes remain queued and are not retried in that generation. RuntimeCore,
provider ABI, shipping, registry/retry/timer, live gameplay, network and device
acceptance remain deferred.

Status: accepted. Default, Debug, Release, ASan+UBSan, TSan, offline Android,
shipping-isolation and durable-transaction checks passed. Fresh Luna Max review
returned `VERDICT: SHIP`. Network, device, RuntimeCore wiring and the user's
normal-gameplay acceptance remain later gates.

## D-028: Runtime award failures do not stop gameplay

M5H creates one `AwardScheduler` only after a Fresh online Active session has
loaded and reconciled the exact durable intent store. `RuntimeCore::update()`
pumps and schedules on the creator thread with the platform wall clock, one
request in flight, and Casual `h=0`. OfflineActive never schedules.

A permanent protocol failure, invalid scheduler state, or durable confirmation
failure destroys award scheduling for that session generation but leaves the
gameplay session Active and the durable intent Queued. A later fresh session
must reconcile before retry. This prevents an achievement-server failure from
interrupting gameplay without adding timers, backoff, UI, provider ABI, schema,
or leaderboard submission.

Status: accepted. Default, Debug and Release were each 11/11; focused
ASan+UBSan and TSan were each 3/3; Android ARM64 shipping linkage passed.
Fresh Luna Max review returned `VERDICT: SHIP`. Network, device, live server,
and the user's normal-gameplay acceptance remain later gates.
