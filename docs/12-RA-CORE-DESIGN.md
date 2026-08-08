# Ontwerp van ra-core.dusk

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Verantwoordelijkheden

`ra-core` is een game-onafhankelijke RetroAchievements-clientadapter. Hij verwerkt account, metadata, sessie, transport, queue en presentatie. Hij neemt nooit zelf een gameplaybeslissing.

## Interne modules

```text
src/
├── mod.cpp
├── RaCore.cpp/.hpp
├── AccountManager.cpp/.hpp
├── CatalogManager.cpp/.hpp
├── SessionManager.cpp/.hpp
├── AwardService.cpp/.hpp
├── IntentStore.cpp/.hpp
├── RetryScheduler.cpp/.hpp
├── Transport.cpp/.hpp
├── BadgeCache.cpp/.hpp
├── StatusModel.cpp/.hpp
├── Redaction.cpp/.hpp
└── protocol/
    ├── RcheevosRequests.cpp/.hpp
    └── RcheevosResponses.cpp/.hpp
```

## Hoofdstate machine

```text
Disabled
  -> WaitingForDisc
  -> HashingDisc
  -> UnsupportedDisc
  -> NeedsAuthentication
  -> Authenticating
  -> FetchingCatalog
  -> StartingSession
  -> Active
  -> OfflineActive
  -> FatalProtocolError
  -> ShuttingDown
```

Transitions zijn expliciet en gelogd zonder credentials. Een state heeft een generation number zodat oude workerresponses niet in een nieuwe sessie worden verwerkt.

## Providerregistratie

Een provider registreert:

```text
provider ID
game ID
console ID
verwachte hashallowlist
provider version
mapping catalog digest
callbacks voor statuswijziging
```

`ra-core` accepteert maximaal één actieve provider voor de geladen disc. Een tweede provider met hetzelfde game-ID is een conflict.

## Catalog manager

Taken:

- metadata uit server of geldige cache laden;
- actieve core set bepalen;
- definitionhashes berekenen;
- mappingcoverage valideren;
- badges asynchroon cachen;
- gewijzigde definitions blokkeren;
- oude catalogus bewaren voor diagnose, niet voor live-awards.

Een persistente catalogus is nooit vers: iedere sessie probeert eerst de catalogus via het netwerk te
laden. Alleen de expliciete transportuitkomsten unavailable of timeout mogen een eerder gevalideerde
catalogus gebruiken, en dan uitsluitend wanneer iedere mappingdefinitionhash exact overeenkomt.
Deze fallback gaat alleen naar `OfflineActive`: er is geen start-session request en awards blijven
inactief. Ambigue serverresponses, parser-, gate- en storagefouten blokkeren de sessie en verwijderen
de cache niet.

## Session manager

Bij start:

1. check gamehash;
2. check accounttoken;
3. fetch catalog;
4. start Casual session;
5. build `remote_unlocked = union(softcore, hardcore)`;
6. reconcile pending intents;
7. notify provider `Active`;
8. start ping schedule.

Bij logout of discwissel:

- provider pauzeren;
- nieuwe factsubmissions weigeren;
- inflight completions veilig afhandelen of annuleren;
- sessiegeneration verhogen;
- token alleen bij expliciete logout verwijderen.

## Awardservice

`submit_fact` retourneert direct een lokale status:

- `MOD_OK`: fact geaccepteerd en durable intent bestaat;
- `MOD_CONFLICT`: achievement al unlocked of pending;
- `MOD_UNAVAILABLE`: geen actieve sessie of mapping geblokkeerd;
- `MOD_INVALID_ARGUMENT`: malformed evidence of ID;
- `MOD_ERROR`: persistencefout; niets wordt verstuurd.

De service schrijft de intent vóór terugkeer durable weg. Anders kan een provider denken dat het feit is geregistreerd terwijl een processkill het verliest.

## Transport

`Transport` zet `rc_api_request_t` om naar `HttpService`:

- `post_data` niet leeg: POST;
- anders GET;
- vaste user-agent met eigen clientnaam en versie;
- timeout per requesttype;
- responsebodylimiet;
- geen redirects naar HTTP;
- callbacks naar completionqueue;
- redactie vóór logging.

## Retry scheduler

Exponential backoff met jitter, bijvoorbeeld:

```text
5 s, 15 s, 45 s, 2 min, 5 min, 15 min, 30 min
```

Respecteer serverheaders wanneer aanwezig. Reset backoff na succes. Resume veroorzaakt geen gelijktijdige retry van alle intents; verspreid de queue.

## UI

Minimale panelstatus:

- account/display name;
- Casual-label;
- game en hashstatus;
- sessiestatus;
- unlocked/pending/blocked counts;
- laatste netwerkstatus;
- mappingcoverage;
- logout en retryknop;
- geen spectator- of Hardcoreknop.

Achievementtoast verschijnt pas wanneer de server de award bevestigt. Een lokale `pending` melding kan optioneel anders worden vormgegeven om geen valse bevestiging te tonen.

## Shutdown

Volgorde:

1. stop nieuwe facts;
2. persist queue en status;
3. cancel transportrequests;
4. wait/join workers met bounded timeout;
5. drop providerregistratie;
6. vernietig rcheevos responseobjects;
7. unregister UI en callbacks.

## M4F3 shipping wiring

The shipping `ra-core.dusk` owns account state, catalog state, catalog transport, and
start-session transport in dependency-safe destruction order. Catalog POSTs use the existing
form encoder, fixed User-Agent, 15 second timeout, and protocol response bound. HTTP callbacks
only copy a bounded borrowed response into the generation-checked orchestrator inbox; creator
thread update performs all session transitions. Only unavailable and timeout may use a fully
matched persisted catalog. Registration constructs all state and transports before publication.
