#include "catalog_persistent_storage_fake.h"

#include <stdlib.h>
#include <string.h>

typedef struct FakeBuffer {
    ModContext* owner;
    size_t size;
    unsigned char bytes[];
} FakeBuffer;

static CatalogPersistentStorageFake* active_fake;

static void wipe(void* data, size_t size) {
    volatile unsigned char* bytes = (volatile unsigned char*)data;
    while (size--) *bytes++ = 0;
}

static bool valid_call(
    CatalogPersistentStorageFake* fake, ModContext* context, const char* path) {
    const bool valid = fake != NULL && context == fake->owner && path != NULL;
    if (valid)
        fake->path_matched = strcmp(path, fake->expected_path) == 0;
    return valid && fake->path_matched;
}

static PersistentStorageResult fake_read(
    ModContext* context, const char* path, ResourceBuffer* out) {
    CatalogPersistentStorageFake* fake = active_fake;
    if (out == NULL) return PERSISTENT_STORAGE_INVALID_ARGUMENT;
    *out = (ResourceBuffer)RESOURCE_BUFFER_INIT;
    if (!valid_call(fake, context, path)) return PERSISTENT_STORAGE_INVALID_ARGUMENT;
    ++fake->read_calls;
    if (fake->read_result != PERSISTENT_STORAGE_OK) return fake->read_result;
    if (!fake->has_slot) return PERSISTENT_STORAGE_NOT_FOUND;

    FakeBuffer* allocation = malloc(sizeof(*allocation) + fake->slot_size);
    if (allocation == NULL) return PERSISTENT_STORAGE_IO_ERROR;
    allocation->owner = context;
    allocation->size = fake->slot_size;
    if (fake->slot_size != 0)
        memcpy(allocation->bytes, fake->slot, fake->slot_size);
    out->struct_size = sizeof(*out);
    out->data = allocation->bytes;
    out->size = fake->slot_size;
    return PERSISTENT_STORAGE_OK;
}

static void fake_free(ModContext* context, ResourceBuffer* buffer) {
    CatalogPersistentStorageFake* fake = active_fake;
    if (fake == NULL || buffer == NULL || buffer->data == NULL) return;
    FakeBuffer* allocation =
        (FakeBuffer*)((unsigned char*)buffer->data - offsetof(FakeBuffer, bytes));
    if (context != allocation->owner) return;
    wipe(allocation->bytes, allocation->size);
    fake->free_wiped = true;
    wipe(allocation, sizeof(*allocation));
    free(allocation);
    *buffer = (ResourceBuffer)RESOURCE_BUFFER_INIT;
    ++fake->free_calls;
}

static PersistentStorageResult fake_write(
    ModContext* context, const char* path, const void* data, size_t size) {
    CatalogPersistentStorageFake* fake = active_fake;
    if (!valid_call(fake, context, path) || (size != 0 && data == NULL))
        return PERSISTENT_STORAGE_INVALID_ARGUMENT;
    ++fake->write_calls;
    if (fake->write_result != PERSISTENT_STORAGE_OK) return fake->write_result;
    if (size > PERSISTENT_STORAGE_FILE_MAX_SIZE) return PERSISTENT_STORAGE_TOO_LARGE;
    if (size != 0) memcpy(fake->slot, data, size);
    if (size < fake->slot_size) wipe(fake->slot + size, fake->slot_size - size);
    fake->slot_size = size;
    fake->has_slot = true;
    return PERSISTENT_STORAGE_OK;
}

static PersistentStorageResult fake_remove(ModContext* context, const char* path) {
    CatalogPersistentStorageFake* fake = active_fake;
    if (!valid_call(fake, context, path)) return PERSISTENT_STORAGE_INVALID_ARGUMENT;
    ++fake->remove_calls;
    if (fake->remove_result != PERSISTENT_STORAGE_OK) return fake->remove_result;
    if (!fake->has_slot) return PERSISTENT_STORAGE_NOT_FOUND;
    wipe(fake->slot, fake->slot_size);
    fake->slot_size = 0;
    fake->has_slot = false;
    return PERSISTENT_STORAGE_OK;
}

bool catalog_persistent_storage_fake_init(
    CatalogPersistentStorageFake* fake, ModContext* owner) {
    memset(fake, 0, sizeof(*fake));
    fake->slot = malloc(CATALOG_STORAGE_FAKE_CAPACITY);
    if (fake->slot == NULL) return false;
    fake->service.header = (ServiceHeader)SERVICE_HEADER(
        PersistentStorageService, PERSISTENT_STORAGE_SERVICE_MAJOR,
        PERSISTENT_STORAGE_SERVICE_MINOR);
    fake->service.read = fake_read;
    fake->service.free = fake_free;
    fake->service.write = fake_write;
    fake->service.remove = fake_remove;
    fake->owner = owner;
    strcpy(fake->expected_path, "catalog/game-3934.v1");
    fake->read_result = PERSISTENT_STORAGE_OK;
    fake->write_result = PERSISTENT_STORAGE_OK;
    fake->remove_result = PERSISTENT_STORAGE_OK;
    active_fake = fake;
    return true;
}

bool catalog_persistent_storage_fake_set_expected_path(
    CatalogPersistentStorageFake* fake, const char* path) {
    if (fake == NULL || path == NULL || strlen(path) > PERSISTENT_STORAGE_PATH_MAX_SIZE)
        return false;
    strcpy(fake->expected_path, path);
    return true;
}

void catalog_persistent_storage_fake_destroy(CatalogPersistentStorageFake* fake) {
    if (active_fake == fake) active_fake = NULL;
    if (fake->slot != NULL) {
        wipe(fake->slot, CATALOG_STORAGE_FAKE_CAPACITY);
        free(fake->slot);
    }
    fake->slot = NULL;
    fake->slot_size = 0;
    fake->has_slot = false;
}

bool catalog_persistent_storage_fake_set_slot(
    CatalogPersistentStorageFake* fake, const void* data, size_t size) {
    if (fake == NULL || size > CATALOG_STORAGE_FAKE_CAPACITY ||
        (size != 0 && data == NULL))
        return false;
    if (size != 0) memcpy(fake->slot, data, size);
    if (size < fake->slot_size) wipe(fake->slot + size, fake->slot_size - size);
    fake->slot_size = size;
    fake->has_slot = true;
    return true;
}
