#pragma once

#if defined(__has_include_next) && __has_include_next(<mods/svc/secret_storage.h>)
#include_next <mods/svc/secret_storage.h>
#else

#include "mods/svc/resource.h"

#define SECRET_STORAGE_SERVICE_ID "dev.twilitrealm.dusklight.secret_storage"
#define SECRET_STORAGE_SERVICE_MAJOR 1u
#define SECRET_STORAGE_SERVICE_MINOR 0u

#define SECRET_STORAGE_KEY_MAX_SIZE 128u
#define SECRET_STORAGE_VALUE_MAX_SIZE (64u * 1024u)

typedef enum SecretStorageResult {
    SECRET_STORAGE_OK = 0,
    SECRET_STORAGE_NOT_FOUND = 1,
    SECRET_STORAGE_INVALID_ARGUMENT = 2,
    SECRET_STORAGE_TOO_LARGE = 3,
    SECRET_STORAGE_UNAVAILABLE = 4,
    SECRET_STORAGE_CORRUPT = 5,
    SECRET_STORAGE_KEY_INVALIDATED = 6,
    SECRET_STORAGE_IO_ERROR = 7,
} SecretStorageResult;

typedef struct SecretStorageService {
    ServiceHeader header;
    SecretStorageResult (*get)(ModContext* ctx, const char* key, ResourceBuffer* out_buffer);
    void (*free)(ModContext* ctx, ResourceBuffer* buffer);
    SecretStorageResult (*put)(ModContext* ctx, const char* key,
        const void* data, size_t size);
    SecretStorageResult (*remove)(ModContext* ctx, const char* key);
} SecretStorageService;

#ifdef __cplusplus
#include "mods/service.hpp"

#if defined(__has_include) && __has_include(<mods/meta.hpp>)
template <>
struct mods::ServiceTraits<SecretStorageService> {
    static constexpr const char* id = SECRET_STORAGE_SERVICE_ID;
    static constexpr uint16_t major_version = SECRET_STORAGE_SERVICE_MAJOR;
};
#else
template <>
struct dusk::mods::ServiceTraits<SecretStorageService> {
    static constexpr const char* id = SECRET_STORAGE_SERVICE_ID;
    static constexpr uint16_t major_version = SECRET_STORAGE_SERVICE_MAJOR;
};
#endif
#endif

#endif
