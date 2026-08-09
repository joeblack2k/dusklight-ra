#pragma once

#if defined(__has_include_next) && __has_include_next(<mods/svc/disc.h>)
#include_next <mods/svc/disc.h>
#else

#include "mods/api.h"

#define DISC_SERVICE_ID "dev.twilitrealm.dusklight.disc"
#define DISC_SERVICE_MAJOR 1u
#define DISC_SERVICE_MINOR 0u

typedef enum DiscResult {
    DISC_OK = 0,
    DISC_UNAVAILABLE = 1,
    DISC_INVALID_ARGUMENT = 2,
    DISC_OUT_OF_RANGE = 3,
    DISC_GENERATION_CHANGED = 4,
    DISC_IO_ERROR = 5,
} DiscResult;

typedef struct DiscInfo {
    uint32_t struct_size;
    char game_id[7];
    uint64_t logical_size;
    uint64_t generation;
} DiscInfo;

#define DISC_INFO_INIT {sizeof(DiscInfo)}

typedef struct DiscService {
    ServiceHeader header;
    DiscResult (*get_info)(ModContext* ctx, DiscInfo* out_info);
    DiscResult (*read_at)(ModContext* ctx, uint64_t expected_generation,
        uint64_t offset, void* buffer, size_t size);
} DiscService;

#ifdef __cplusplus
#include "mods/service.hpp"

static_assert(sizeof(DiscResult) == sizeof(int),
    "disc SDK enums must be int-sized; do not build mods with -fshort-enums");

#if defined(__has_include) && __has_include(<mods/meta.hpp>)
template <>
struct mods::ServiceTraits<DiscService> {
    static constexpr const char* id = DISC_SERVICE_ID;
    static constexpr uint16_t major_version = DISC_SERVICE_MAJOR;
};
#else
template <>
struct dusk::mods::ServiceTraits<DiscService> {
    static constexpr const char* id = DISC_SERVICE_ID;
    static constexpr uint16_t major_version = DISC_SERVICE_MAJOR;
};
#endif
#else
_Static_assert(sizeof(DiscResult) == sizeof(int),
    "disc SDK enums must be int-sized; do not build mods with -fshort-enums");
#endif

#endif
