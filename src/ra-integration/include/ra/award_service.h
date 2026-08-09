#pragma once

#include "mods/api.h"
#include <stddef.h>
#include <stdint.h>

#define RA_AWARD_SERVICE_ID "dev.dusklight.ra.award"
#define RA_AWARD_SERVICE_MAJOR 1u
#define RA_AWARD_SERVICE_MINOR 2u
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
#define RA_MAPPING_LIVE_READY (1u << 0u)
/* Frozen v1 array element size; optional submission metadata lives on RaProviderDesc. */
#define RA_MAPPING_DEFINITION_V1_SIZE sizeof(RaMappingDefinition)

typedef struct RaProviderDesc {
    uint32_t struct_size;
    uint32_t game_id;
    uint32_t console_id;
    /* Optional compatibility metadata; the fixed USA runtime may ignore it. */
    const char* const* allowed_hashes;
    size_t allowed_hash_count;
    const RaMappingDefinition* mappings;
    size_t mapping_count;
    const char* const* mapping_revisions;
    const uint32_t* mapping_flags;
} RaProviderDesc;

#define RA_MAPPING_DEFINITION_INIT {sizeof(RaMappingDefinition), 0u, {0}}
#define RA_PROVIDER_DESC_INIT {sizeof(RaProviderDesc), 0u, 0u, NULL, 0u, NULL, 0u, NULL, NULL}
#define RA_PROVIDER_DESC_V1_SIZE offsetof(RaProviderDesc, mapping_revisions)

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

typedef struct RaFactSubmission {
    uint32_t struct_size;
    uint32_t achievement_id;
    uint8_t fact_fingerprint[32];
    uint64_t occurred_at_unix_ms;
    uint64_t monotonic_sequence;
    const uint8_t* evidence;
    size_t evidence_size;
} RaFactSubmission;

#define RA_FACT_SUBMISSION_INIT {sizeof(RaFactSubmission), 0u, {0}, 0u, 0u, NULL, 0u}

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
    ModResult (*submit_fact)(ModContext* ctx, uint64_t handle, const RaFactSubmission* fact);
} RaAwardService;

#define RA_AWARD_SERVICE_V1_SIZE offsetof(RaAwardService, submit_fact)

#if UINTPTR_MAX == UINT64_MAX
#define RA_ABI_POINTER_SIZE 8u
#define RA_ABI_PROVIDER_V1_SIZE 48u
#define RA_ABI_PROVIDER_SIZE 64u
#define RA_ABI_FACT_EVIDENCE_OFFSET 56u
#define RA_ABI_FACT_EVIDENCE_SIZE_OFFSET 64u
#define RA_ABI_FACT_SIZE 72u
#elif UINTPTR_MAX == UINT32_MAX
#define RA_ABI_POINTER_SIZE 4u
#define RA_ABI_PROVIDER_V1_SIZE 28u
#define RA_ABI_PROVIDER_SIZE 36u
#define RA_ABI_FACT_EVIDENCE_OFFSET 56u
#define RA_ABI_FACT_EVIDENCE_SIZE_OFFSET 60u
#define RA_ABI_FACT_SIZE 64u
#else
#error "unsupported pointer width"
#endif

#ifdef __cplusplus
#include "mods/service.hpp"

static_assert(sizeof(RaSessionState) == sizeof(int),
    "award SDK enums must be int-sized; do not build mods with -fshort-enums");
static_assert(sizeof(RaMappingDefinition) == 40u &&
    offsetof(RaMappingDefinition, struct_size) == 0u &&
    offsetof(RaMappingDefinition, achievement_id) == 4u &&
    offsetof(RaMappingDefinition, expected_definition_sha256) == 8u,
    "mapping v1 ABI changed");
static_assert(offsetof(RaProviderDesc, struct_size) == 0u &&
    offsetof(RaProviderDesc, game_id) == 4u &&
    offsetof(RaProviderDesc, console_id) == 8u &&
    offsetof(RaProviderDesc, allowed_hashes) == (RA_ABI_POINTER_SIZE == 8u ? 16u : 12u) &&
    offsetof(RaProviderDesc, mappings) == (RA_ABI_POINTER_SIZE == 8u ? 32u : 24u) &&
    RA_PROVIDER_DESC_V1_SIZE == RA_ABI_PROVIDER_V1_SIZE &&
    sizeof(RaProviderDesc) == RA_ABI_PROVIDER_SIZE &&
    offsetof(RaProviderDesc, mapping_revisions) == RA_ABI_PROVIDER_V1_SIZE &&
    offsetof(RaProviderDesc, mapping_flags) ==
        (RA_ABI_POINTER_SIZE == 8u ? 56u : 32u),
    "provider ABI changed");
static_assert(offsetof(RaFactSubmission, struct_size) == 0u &&
    offsetof(RaFactSubmission, achievement_id) == 4u &&
    offsetof(RaFactSubmission, fact_fingerprint) == 8u &&
    offsetof(RaFactSubmission, occurred_at_unix_ms) == 40u &&
    offsetof(RaFactSubmission, monotonic_sequence) == 48u &&
    offsetof(RaFactSubmission, evidence) == RA_ABI_FACT_EVIDENCE_OFFSET &&
    offsetof(RaFactSubmission, evidence_size) == RA_ABI_FACT_EVIDENCE_SIZE_OFFSET &&
    sizeof(RaFactSubmission) == RA_ABI_FACT_SIZE &&
    RA_AWARD_SERVICE_V1_SIZE == (RA_ABI_POINTER_SIZE == 8u ? 32u : 20u) &&
    sizeof(RaAwardService) == (RA_ABI_POINTER_SIZE == 8u ? 40u : 24u),
    "fact or service ABI changed");

#if defined(__has_include) && __has_include(<mods/meta.hpp>)
template <>
struct mods::ServiceTraits<RaAwardService> {
#else
template <>
struct dusk::mods::ServiceTraits<RaAwardService> {
#endif
    static constexpr const char* id = RA_AWARD_SERVICE_ID;
    static constexpr uint16_t major_version = RA_AWARD_SERVICE_MAJOR;
};
#else
_Static_assert(sizeof(RaSessionState) == sizeof(int),
    "award SDK enums must be int-sized; do not build mods with -fshort-enums");
_Static_assert(sizeof(RaMappingDefinition) == 40u &&
    offsetof(RaMappingDefinition, struct_size) == 0u &&
    offsetof(RaMappingDefinition, achievement_id) == 4u &&
    offsetof(RaMappingDefinition, expected_definition_sha256) == 8u,
    "mapping v1 ABI changed");
_Static_assert(offsetof(RaProviderDesc, struct_size) == 0u &&
    offsetof(RaProviderDesc, game_id) == 4u &&
    offsetof(RaProviderDesc, console_id) == 8u &&
    offsetof(RaProviderDesc, allowed_hashes) == (RA_ABI_POINTER_SIZE == 8u ? 16u : 12u) &&
    offsetof(RaProviderDesc, mappings) == (RA_ABI_POINTER_SIZE == 8u ? 32u : 24u) &&
    RA_PROVIDER_DESC_V1_SIZE == RA_ABI_PROVIDER_V1_SIZE &&
    sizeof(RaProviderDesc) == RA_ABI_PROVIDER_SIZE &&
    offsetof(RaProviderDesc, mapping_revisions) == RA_ABI_PROVIDER_V1_SIZE &&
    offsetof(RaProviderDesc, mapping_flags) ==
        (RA_ABI_POINTER_SIZE == 8u ? 56u : 32u),
    "provider ABI changed");
_Static_assert(offsetof(RaFactSubmission, struct_size) == 0u &&
    offsetof(RaFactSubmission, achievement_id) == 4u &&
    offsetof(RaFactSubmission, fact_fingerprint) == 8u &&
    offsetof(RaFactSubmission, occurred_at_unix_ms) == 40u &&
    offsetof(RaFactSubmission, monotonic_sequence) == 48u &&
    offsetof(RaFactSubmission, evidence) == RA_ABI_FACT_EVIDENCE_OFFSET &&
    offsetof(RaFactSubmission, evidence_size) == RA_ABI_FACT_EVIDENCE_SIZE_OFFSET &&
    sizeof(RaFactSubmission) == RA_ABI_FACT_SIZE &&
    RA_AWARD_SERVICE_V1_SIZE == (RA_ABI_POINTER_SIZE == 8u ? 32u : 20u) &&
    sizeof(RaAwardService) == (RA_ABI_POINTER_SIZE == 8u ? 40u : 24u),
    "fact or service ABI changed");
#endif
