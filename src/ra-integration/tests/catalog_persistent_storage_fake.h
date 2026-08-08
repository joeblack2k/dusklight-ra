#pragma once

#include "mods/svc/persistent_storage.h"

#include <stdbool.h>
#include <stddef.h>

#define CATALOG_STORAGE_FAKE_CAPACITY (PERSISTENT_STORAGE_FILE_MAX_SIZE + 1u)

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CatalogPersistentStorageFake {
    PersistentStorageService service;
    ModContext* owner;
    PersistentStorageResult read_result;
    PersistentStorageResult write_result;
    PersistentStorageResult remove_result;
    unsigned char* slot;
    size_t slot_size;
    unsigned int read_calls;
    unsigned int free_calls;
    unsigned int write_calls;
    unsigned int remove_calls;
    bool has_slot;
    bool free_wiped;
    bool path_matched;
    char expected_path[PERSISTENT_STORAGE_PATH_MAX_SIZE + 1u];
} CatalogPersistentStorageFake;

bool catalog_persistent_storage_fake_init(
    CatalogPersistentStorageFake* fake, ModContext* owner);
void catalog_persistent_storage_fake_destroy(CatalogPersistentStorageFake* fake);
bool catalog_persistent_storage_fake_set_slot(
    CatalogPersistentStorageFake* fake, const void* data, size_t size);
bool catalog_persistent_storage_fake_set_expected_path(
    CatalogPersistentStorageFake* fake, const char* path);

#ifdef __cplusplus
}
#endif
