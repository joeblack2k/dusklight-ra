#include "account_secret_storage_fake.h"

#include <stdlib.h>
#include <string.h>

typedef struct FakeBuffer {
    ModContext* owner;
    size_t size;
    unsigned char bytes[];
} FakeBuffer;

static AccountSecretStorageFake* active_fake;

static void wipe(void* data, size_t size) {
    volatile unsigned char* bytes = (volatile unsigned char*)data;
    while (size--) *bytes++ = 0;
}

static SecretStorageResult fake_get(ModContext* context, const char* key, ResourceBuffer* out) {
    AccountSecretStorageFake* fake = active_fake;
    if (out == NULL) return SECRET_STORAGE_INVALID_ARGUMENT;
    *out = (ResourceBuffer)RESOURCE_BUFFER_INIT;
    if (fake == NULL || context != fake->owner || key == NULL) return SECRET_STORAGE_INVALID_ARGUMENT;
    ++fake->get_calls;
    if (fake->get_result != SECRET_STORAGE_OK) return fake->get_result;
    if (!fake->has_slot) return SECRET_STORAGE_NOT_FOUND;

    FakeBuffer* allocation = malloc(sizeof(*allocation) + fake->slot_size);
    if (allocation == NULL) return SECRET_STORAGE_IO_ERROR;
    allocation->owner = context;
    allocation->size = fake->slot_size;
    if (fake->slot_size != 0) memcpy(allocation->bytes, fake->slot, fake->slot_size);
    out->struct_size = sizeof(*out);
    out->data = allocation->bytes;
    out->size = fake->slot_size;
    return SECRET_STORAGE_OK;
}

static void fake_free(ModContext* context, ResourceBuffer* buffer) {
    AccountSecretStorageFake* fake = active_fake;
    if (fake == NULL || buffer == NULL || buffer->data == NULL) return;
    FakeBuffer* allocation = (FakeBuffer*)((unsigned char*)buffer->data - offsetof(FakeBuffer, bytes));
    if (context != allocation->owner) return;
    wipe(allocation->bytes, allocation->size);
    fake->free_wiped = true;
    wipe(allocation, sizeof(*allocation));
    free(allocation);
    *buffer = (ResourceBuffer)RESOURCE_BUFFER_INIT;
    ++fake->free_calls;
}

static SecretStorageResult fake_put(
    ModContext* context, const char* key, const void* data, size_t size) {
    AccountSecretStorageFake* fake = active_fake;
    if (fake == NULL || context != fake->owner || key == NULL || (size != 0 && data == NULL))
        return SECRET_STORAGE_INVALID_ARGUMENT;
    ++fake->put_calls;
    if (fake->put_result != SECRET_STORAGE_OK) return fake->put_result;
    if (size > sizeof(fake->slot)) return SECRET_STORAGE_TOO_LARGE;
    if (size != 0) memcpy(fake->slot, data, size);
    if (size < fake->slot_size) wipe(fake->slot + size, fake->slot_size - size);
    fake->slot_size = size;
    fake->has_slot = true;
    return SECRET_STORAGE_OK;
}

static SecretStorageResult fake_remove(ModContext* context, const char* key) {
    AccountSecretStorageFake* fake = active_fake;
    if (fake == NULL || context != fake->owner || key == NULL) return SECRET_STORAGE_INVALID_ARGUMENT;
    ++fake->remove_calls;
    if (fake->remove_result != SECRET_STORAGE_OK) return fake->remove_result;
    if (!fake->has_slot) return SECRET_STORAGE_NOT_FOUND;
    wipe(fake->slot, fake->slot_size);
    fake->slot_size = 0;
    fake->has_slot = false;
    return SECRET_STORAGE_OK;
}

void account_secret_storage_fake_init(AccountSecretStorageFake* fake, ModContext* owner) {
    memset(fake, 0, sizeof(*fake));
    fake->service.header = (ServiceHeader)SERVICE_HEADER(
        SecretStorageService, SECRET_STORAGE_SERVICE_MAJOR, SECRET_STORAGE_SERVICE_MINOR);
    fake->service.get = fake_get;
    fake->service.free = fake_free;
    fake->service.put = fake_put;
    fake->service.remove = fake_remove;
    fake->owner = owner;
    fake->get_result = SECRET_STORAGE_OK;
    fake->put_result = SECRET_STORAGE_OK;
    fake->remove_result = SECRET_STORAGE_OK;
    active_fake = fake;
}

void account_secret_storage_fake_destroy(AccountSecretStorageFake* fake) {
    if (active_fake == fake) active_fake = NULL;
    wipe(fake->slot, sizeof(fake->slot));
    fake->slot_size = 0;
    fake->has_slot = false;
}

void account_secret_storage_fake_set_slot(
    AccountSecretStorageFake* fake, const void* data, size_t size) {
    if (size > sizeof(fake->slot)) abort();
    if (size != 0) memcpy(fake->slot, data, size);
    if (size < fake->slot_size) wipe(fake->slot + size, fake->slot_size - size);
    fake->slot_size = size;
    fake->has_slot = true;
}
