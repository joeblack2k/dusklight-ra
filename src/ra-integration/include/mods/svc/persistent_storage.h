#pragma once

#if defined(__has_include_next) && __has_include_next(<mods/svc/persistent_storage.h>)
#include_next <mods/svc/persistent_storage.h>
#else

#include "mods/svc/resource.h"

#define PERSISTENT_STORAGE_SERVICE_ID "dev.twilitrealm.dusklight.persistent_storage"
#define PERSISTENT_STORAGE_SERVICE_MAJOR 1u
#define PERSISTENT_STORAGE_SERVICE_MINOR 0u

#define PERSISTENT_STORAGE_PATH_MAX_SIZE 240u
#define PERSISTENT_STORAGE_SEGMENT_MAX_SIZE 64u
#define PERSISTENT_STORAGE_FILE_MAX_SIZE (2u * 1024u * 1024u)
#define PERSISTENT_STORAGE_QUOTA_MAX_SIZE (16u * 1024u * 1024u)
#define PERSISTENT_STORAGE_QUOTA_MAX_FILES 256u

typedef enum PersistentStorageResult {
    PERSISTENT_STORAGE_OK = 0,
    PERSISTENT_STORAGE_NOT_FOUND = 1,
    PERSISTENT_STORAGE_INVALID_ARGUMENT = 2,
    PERSISTENT_STORAGE_TOO_LARGE = 3,
    PERSISTENT_STORAGE_QUOTA_EXCEEDED = 4,
    PERSISTENT_STORAGE_CORRUPT = 5,
    PERSISTENT_STORAGE_IO_ERROR = 6,
} PersistentStorageResult;

typedef struct PersistentStorageService {
    ServiceHeader header;
    PersistentStorageResult (*read)(ModContext* ctx, const char* path, ResourceBuffer* out_buffer);
    void (*free)(ModContext* ctx, ResourceBuffer* buffer);
    PersistentStorageResult (*write)(ModContext* ctx, const char* path,
        const void* data, size_t size);
    PersistentStorageResult (*remove)(ModContext* ctx, const char* path);
} PersistentStorageService;

#ifdef __cplusplus
#include "mods/service.hpp"

#if defined(__has_include) && __has_include(<mods/meta.hpp>)
template <>
struct mods::ServiceTraits<PersistentStorageService> {
    static constexpr const char* id = PERSISTENT_STORAGE_SERVICE_ID;
    static constexpr uint16_t major_version = PERSISTENT_STORAGE_SERVICE_MAJOR;
};
#else
template <>
struct dusk::mods::ServiceTraits<PersistentStorageService> {
    static constexpr const char* id = PERSISTENT_STORAGE_SERVICE_ID;
    static constexpr uint16_t major_version = PERSISTENT_STORAGE_SERVICE_MAJOR;
};
#endif
#endif

#endif
