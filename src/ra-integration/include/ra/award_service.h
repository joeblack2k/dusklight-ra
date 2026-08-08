#pragma once

#include "mods/api.h"

#define RA_AWARD_SERVICE_ID "dev.dusklight.ra.award"
#define RA_AWARD_SERVICE_MAJOR 1u
#define RA_AWARD_SERVICE_MINOR 1u
#define RA_AWARD_INVALID_HANDLE UINT64_C(0)

typedef enum RaSessionState {
    RA_SESSION_DISABLED = 0,
    RA_SESSION_WAITING_FOR_DISC = 1,
    RA_SESSION_HASHING_DISC = 2,
    RA_SESSION_UNSUPPORTED_DISC = 3,
    RA_SESSION_NEEDS_AUTHENTICATION = 4,
    RA_SESSION_AUTHENTICATING = 5,
    RA_SESSION_FETCHING_CATALOG = 6,
    RA_SESSION_STARTING_SESSION = 7,
    RA_SESSION_ACTIVE = 8,
    RA_SESSION_OFFLINE_ACTIVE = 9,
    RA_SESSION_BLOCKED = 10,
    RA_SESSION_SHUTTING_DOWN = 11,
} RaSessionState;

typedef struct RaMappingDefinition {
    uint32_t struct_size;
    uint32_t achievement_id;
    uint8_t expected_definition_sha256[32];
} RaMappingDefinition;

typedef struct RaProviderDesc {
    uint32_t struct_size;
    uint32_t game_id;
    uint32_t console_id;
    const char* const* allowed_hashes;
    size_t allowed_hash_count;
    const RaMappingDefinition* mappings;
    size_t mapping_count;
} RaProviderDesc;

#define RA_MAPPING_DEFINITION_INIT {sizeof(RaMappingDefinition), 0u, {0}}
#define RA_PROVIDER_DESC_INIT {sizeof(RaProviderDesc), 0u, 0u, NULL, 0u, NULL, 0u}

typedef struct RaProviderState {
    uint32_t struct_size;
    RaSessionState session_state;
    uint64_t session_generation;
    uint64_t provider_generation;
    uint64_t disc_generation;
    uint32_t game_id;
    char disc_id[7];
    char game_hash[33];
} RaProviderState;

#define RA_PROVIDER_STATE_INIT \
    {sizeof(RaProviderState), RA_SESSION_DISABLED, 0u, 0u, 0u, 0u, {0}, {0}}

/*
 * Future minor versions may append fields only after durable intent exists.
 */
typedef struct RaAwardService {
    ServiceHeader header;
    ModResult (*register_provider)(
        ModContext* ctx, const RaProviderDesc* descriptor, uint64_t* out_handle);
    ModResult (*unregister_provider)(ModContext* ctx, uint64_t handle);
    ModResult (*get_state)(ModContext* ctx, uint64_t handle, RaProviderState* out_state);
} RaAwardService;

#ifdef __cplusplus
#include "mods/service.hpp"

static_assert(sizeof(RaSessionState) == sizeof(int),
    "award SDK enums must be int-sized; do not build mods with -fshort-enums");

template <>
struct dusk::mods::ServiceTraits<RaAwardService> {
    static constexpr const char* id = RA_AWARD_SERVICE_ID;
    static constexpr uint16_t major_version = RA_AWARD_SERVICE_MAJOR;
};
#else
_Static_assert(sizeof(RaSessionState) == sizeof(int),
    "award SDK enums must be int-sized; do not build mods with -fshort-enums");
#endif
