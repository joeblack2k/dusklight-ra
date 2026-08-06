# Code-skeletten

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

Deze codeblokken leggen structuur en invarianten vast. De agent past includes en exacte hostservicevelden aan de gepinde baseline aan en maakt ieder blok compileerbaar met tests.

## Eigen bronboom

```text
src/ra-integration/
├── CMakeLists.txt
├── cmake/
│   └── Rcheevos.cmake
├── include/
│   └── ra/award_service.h
├── mods/
│   ├── ra_core/
│   │   ├── CMakeLists.txt
│   │   ├── mod.json
│   │   └── src/
│   └── tp_gz2e01_ra/
│       ├── CMakeLists.txt
│       ├── mod.json
│       ├── mappings/
│       └── src/
└── tests/
```

## Top-level CMake

```cmake
cmake_minimum_required(VERSION 3.25)
project(dusklight_ra LANGUAGES C CXX)

set(DUSK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../dusklight" CACHE PATH "Dusklight source")
set(DUSK_GAME_SOLIB "" CACHE FILEPATH "Matching Android libmain.so")
set(RCHEEVOS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/rcheevos" CACHE PATH "rcheevos v12.4.0")

add_subdirectory("${DUSK_DIR}/sdk" dusk-sdk EXCLUDE_FROM_ALL)
include(cmake/Rcheevos.cmake)

add_subdirectory(mods/ra_core)
add_subdirectory(mods/tp_gz2e01_ra)
enable_testing()
add_subdirectory(tests)
```

## `ra_core/CMakeLists.txt`

```cmake
add_mod(ra_core
    SOURCES
        src/mod.cpp
        src/RaCore.cpp
        src/AccountManager.cpp
        src/CatalogManager.cpp
        src/SessionManager.cpp
        src/AwardService.cpp
        src/IntentStore.cpp
        src/Transport.cpp
        src/Redaction.cpp
    MOD_JSON mod.json
    RES_DIR res
)

target_include_directories(ra_core PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../include
)
target_link_libraries(ra_core PRIVATE rcheevos_static)
target_compile_definitions(ra_core PRIVATE
    RA_HARDCORE_ALLOWED=0
    RA_SPECTATOR_ALLOWED=0
)
```

## `ra_core/mod.json`

```json
{
  "id": "dev.dusklight.ra.core",
  "name": "RetroAchievements Core",
  "version": "0.1.0",
  "author": "Dusklight RA project",
  "description": "Casual-only RetroAchievements transport, session and queue services."
}
```

## `tp_gz2e01_ra/mod.json`

```json
{
  "id": "dev.dusklight.ra.tp-gz2e01",
  "name": "Twilight Princess USA RetroAchievements Provider",
  "version": "0.1.0",
  "author": "Dusklight RA project",
  "description": "Semantic achievement facts for GameCube USA GZ2E01."
}
```

## `RaAwardService` header

```c
#pragma once
#include <mods/api.h>

#define RA_AWARD_SERVICE_ID "dev.dusklight.ra.award"
#define RA_AWARD_SERVICE_MAJOR 1u
#define RA_AWARD_SERVICE_MINOR 0u

typedef enum RaSessionState {
    RA_SESSION_DISABLED = 0,
    RA_SESSION_WAITING_FOR_DISC = 1,
    RA_SESSION_NEEDS_AUTH = 2,
    RA_SESSION_STARTING = 3,
    RA_SESSION_ACTIVE = 4,
    RA_SESSION_OFFLINE_ACTIVE = 5,
    RA_SESSION_BLOCKED = 6
} RaSessionState;

typedef enum RaAchievementLocalState {
    RA_ACH_UNKNOWN = 0,
    RA_ACH_AVAILABLE = 1,
    RA_ACH_PENDING = 2,
    RA_ACH_UNLOCKED = 3,
    RA_ACH_BLOCKED_DEFINITION = 4,
    RA_ACH_BLOCKED_MAPPING = 5
} RaAchievementLocalState;

typedef struct RaProviderDesc {
    uint32_t struct_size;
    const char* provider_id;
    const char* provider_version;
    uint32_t game_id;
    uint32_t console_id;
    const char* const* allowed_hashes;
    size_t allowed_hash_count;
    const uint8_t* mapping_catalog;
    size_t mapping_catalog_size;
} RaProviderDesc;

typedef struct RaFactSubmission {
    uint32_t struct_size;
    uint32_t achievement_id;
    const char* detector_id;
    const char* mapping_revision;
    uint64_t occurred_at_unix_ms;
    uint64_t sequence;
    const uint8_t* evidence_json;
    size_t evidence_size;
} RaFactSubmission;

typedef struct RaAwardService {
    ServiceHeader header;

    ModResult (*register_provider)(ModContext* ctx, const RaProviderDesc* desc,
                                  uint64_t* out_provider_handle);
    ModResult (*unregister_provider)(ModContext* ctx, uint64_t provider_handle);
    ModResult (*get_session_state)(ModContext* ctx, RaSessionState* out_state);
    ModResult (*get_achievement_state)(ModContext* ctx, uint64_t provider_handle,
                                      uint32_t achievement_id,
                                      RaAchievementLocalState* out_state);
    ModResult (*submit_fact)(ModContext* ctx, uint64_t provider_handle,
                            const RaFactSubmission* fact);
} RaAwardService;

#ifdef __cplusplus
#include <mods/service.hpp>
namespace dusk::mods {
template <> struct ServiceTraits<RaAwardService> {
    static constexpr const char* id = RA_AWARD_SERVICE_ID;
    static constexpr uint16_t major_version = RA_AWARD_SERVICE_MAJOR;
    static constexpr uint16_t minor_version = RA_AWARD_SERVICE_MINOR;
};
}
#endif
```

## Service-export in `ra-core`

```cpp
#include <mods/service.hpp>
#include "ra/award_service.h"

DEFINE_MOD();

namespace {
ModResult register_provider(ModContext* caller, const RaProviderDesc* desc,
                            uint64_t* out_handle) {
    return RaCore::instance().registerProvider(caller, desc, out_handle);
}

ModResult submit_fact(ModContext* caller, uint64_t handle,
                      const RaFactSubmission* fact) {
    return RaCore::instance().submitFact(caller, handle, fact);
}

RaAwardService g_service{
    .header = SERVICE_HEADER(RaAwardService,
                             RA_AWARD_SERVICE_MAJOR,
                             RA_AWARD_SERVICE_MINOR),
    .register_provider = register_provider,
    .unregister_provider = /* wrapper */,
    .get_session_state = /* wrapper */,
    .get_achievement_state = /* wrapper */,
    .submit_fact = submit_fact,
};
}

EXPORT_SERVICE(g_service);
```

## Provider-import

```cpp
#include <mods/service.hpp>
#include <mods/svc/log.h>
#include "ra/award_service.h"

DEFINE_MOD();
IMPORT_SERVICE(LogService, svc_log);
IMPORT_SERVICE(RaAwardService, svc_ra);

namespace {
uint64_t g_provider = 0;

constexpr const char* kHashes[] = {
    "0d02d0c796d09d6df9109ffba0dca877"
};
}

extern "C" MOD_EXPORT ModResult mod_initialize(ModError* error) {
    RaProviderDesc desc{
        .struct_size = sizeof(RaProviderDesc),
        .provider_id = "dev.dusklight.ra.tp-gz2e01",
        .provider_version = "0.1.0",
        .game_id = 3934,
        .console_id = /* RC_CONSOLE_GAMECUBE */,
        .allowed_hashes = kHashes,
        .allowed_hash_count = 1,
        .mapping_catalog = generated_mapping_catalog,
        .mapping_catalog_size = generated_mapping_catalog_size,
    };
    return svc_ra->register_provider(mod_ctx, &desc, &g_provider);
}

extern "C" MOD_EXPORT ModResult mod_update(ModError*) {
    Provider::instance().tick();
    return MOD_OK;
}

extern "C" MOD_EXPORT ModResult mod_shutdown(ModError*) {
    Provider::instance().shutdown();
    if (g_provider != 0) {
        svc_ra->unregister_provider(mod_ctx, g_provider);
        g_provider = 0;
    }
    return MOD_OK;
}
```

## Factsubmit helper

```cpp
bool submitAchievementFact(uint32_t achievementId,
                           std::string_view detector,
                           std::string_view revision,
                           const nlohmann::json& evidence) {
    const std::string canonical = canonicalJson(evidence);
    if (canonical.size() > 8192) {
        return false;
    }

    RaFactSubmission fact{
        .struct_size = sizeof(RaFactSubmission),
        .achievement_id = achievementId,
        .detector_id = detector.data(),
        .mapping_revision = revision.data(),
        .occurred_at_unix_ms = clock::unixMillis(),
        .sequence = EventBus::instance().nextSequence(),
        .evidence_json = reinterpret_cast<const uint8_t*>(canonical.data()),
        .evidence_size = canonical.size(),
    };

    return svc_ra->submit_fact(mod_ctx, g_provider, &fact) == MOD_OK;
}
```

Maak strings nulgetermineerd of wijzig het ABI-contract naar expliciete lengtevelden; vertrouw niet blind op `string_view::data()`.

## Casual requestbuilder

```cpp
static constexpr uint32_t kHardcore = 0;

Expected<OwnedRequest> buildAwardRequest(const Account& account,
                                         const ActiveGame& game,
                                         const Intent& intent) {
    if (game.game_id != 3934 || !game.hash_allowed) {
        return unexpected("unsupported active game");
    }
    if (intent.test_generated) {
        return unexpected("test-generated facts cannot use live transport");
    }

    rc_api_award_achievement_request_t params{};
    params.username = account.username.c_str();
    params.api_token = account.token.c_str();
    params.achievement_id = intent.achievement_id;
    params.hardcore = kHardcore;
    params.game_hash = game.hash.c_str();
    params.seconds_since_unlock = secondsSince(intent.fact_time_unix_ms);

    rc_api_request_t request{};
    const int rc = rc_api_init_award_achievement_request(&request, &params);
    if (rc != RC_OK) {
        return unexpected(rc_error_str(rc));
    }
    return OwnedRequest{request};
}
```

`OwnedRequest` roept `rc_api_destroy_request` in zijn destructor aan.

## Transportadapter

```cpp
void Transport::send(OwnedRequest request, Completion completion) {
    HttpRequestDesc desc = HTTP_REQUEST_DESC_INIT;
    desc.method = request.get().post_data && request.get().post_data[0]
        ? HTTP_METHOD_POST : HTTP_METHOD_GET;
    desc.url = request.get().url;
    desc.body = reinterpret_cast<const uint8_t*>(request.get().post_data);
    desc.body_size = request.get().post_data
        ? std::strlen(request.get().post_data) : 0;
    desc.timeout_ms = 15000;
    desc.max_response_bytes = 2 * 1024 * 1024;

    // HttpService must copy desc data before returning.
    svc_http->begin(mod_ctx, &desc, onHttpComplete, heapCompletion(completion), nullptr);
}
```

Voeg `Content-Type: application/x-www-form-urlencoded` en eigen User-Agent toe wanneer `post_data` aanwezig is.

## HTTP-service callbackcontract

```c
typedef struct HttpResponseView {
    uint32_t struct_size;
    int32_t transport_error;
    int32_t status_code;
    const HttpHeader* headers;
    size_t header_count;
    const uint8_t* body;
    size_t body_size;
} HttpResponseView;

typedef void (*HttpCompletionFn)(ModContext* ctx,
                                 const HttpResponseView* response,
                                 void* user_data);
```

Responseview is alleen geldig tijdens callback. `ra-core` kopieert wat hij nodig heeft naar zijn game-thread completionqueue.

## Java generieke requestmethode

```java
public static Response request(String method,
                               String url,
                               String[] headerNames,
                               String[] headerValues,
                               byte[] requestBody,
                               int timeoutMs,
                               long maxBodyBytes) {
    if (!"GET".equals(method) && !"POST".equals(method)) {
        return fail(ERROR_INVALID_METHOD, "Unsupported method");
    }

    URL currentUrl = new URL(url);
    if (!"https".equalsIgnoreCase(currentUrl.getProtocol())) {
        return fail(ERROR_UNSUPPORTED_SCHEME, "HTTPS required");
    }

    HttpsURLConnection connection =
        (HttpsURLConnection) currentUrl.openConnection();
    connection.setRequestMethod(method);
    connection.setConnectTimeout(timeoutMs);
    connection.setReadTimeout(timeoutMs);
    connection.setUseCaches(false);
    connection.setInstanceFollowRedirects(false);
    applyHeaders(connection, headerNames, headerValues);

    if ("POST".equals(method)) {
        byte[] body = requestBody != null ? requestBody : new byte[0];
        connection.setDoOutput(true);
        connection.setFixedLengthStreamingMode(body.length);
        try (java.io.OutputStream out = connection.getOutputStream()) {
            out.write(body);
        }
    }

    int status = connection.getResponseCode();
    // Validate redirect target, read bounded body and return headers.
}
```

## Intent store interface

```cpp
class IntentStore {
public:
    Result<void> load();
    Result<void> appendDurable(const Intent& intent);
    Result<void> updateState(const Uuid& id, IntentState state,
                             std::string_view errorClass = {});
    Result<void> reconcile(const std::unordered_set<uint32_t>& remoteUnlocks,
                           const Catalog& catalog);
    std::vector<Intent> due(uint64_t monotonicNow) const;
    bool containsAchievement(uint32_t id) const;
    bool containsFingerprint(std::string_view hash) const;
};
```

## No-damage attemptvoorbeeld

```cpp
struct BossNoDamageAttempt {
    enum class State { Idle, Active, Failed, Completed, Abandoned };

    State state = State::Idle;
    BossId boss{};
    uint64_t attempt_id = 0;
    bool damage_seen = false;

    void on(const DomainEvent& event) {
        std::visit(Overloaded{
            [&](const BossAttemptStarted& e) {
                if (state == State::Idle && e.boss == boss) {
                    state = State::Active;
                    attempt_id = nextAttemptId();
                    damage_seen = false;
                }
            },
            [&](const PlayerDamaged& e) {
                if (state == State::Active && !e.scripted) {
                    damage_seen = true;
                    state = State::Failed;
                }
            },
            [&](const BossDefeated& e) {
                if (state == State::Active && e.boss == boss && !damage_seen) {
                    state = State::Completed;
                    emitFact(/* evidence */);
                }
            },
            [&](const StageExited&) {
                if (state == State::Active) state = State::Abandoned;
            },
            [&](const auto&) {}
        }, event);
    }
};
```

De echte mapping bepaalt of schade vóór `Active`, scripted schade, armor of cutscenes meetellen.

## Credentialparser

```python
from pathlib import Path

def parse_ra_md(path: Path) -> tuple[str, str]:
    data = path.read_text(encoding="utf-8")
    if len(data.encode("utf-8")) > 16 * 1024:
        raise ValueError("credential file too large")

    values: dict[str, str] = {}
    for raw in data.splitlines():
        line = raw.strip()
        lower = line.lower()
        if lower.startswith("retroachievements user:"):
            values["user"] = line.split(":", 1)[1].strip()
        elif lower.startswith("pass:"):
            values["pass"] = line.split(":", 1)[1].strip()

    if not values.get("user") or not values.get("pass"):
        raise ValueError("missing RetroAchievements credentials")
    return values["user"], values["pass"]
```

De productievariant moet duplicates weigeren en buffers best-effort wissen. Tests mogen alleen placeholders gebruiken.
