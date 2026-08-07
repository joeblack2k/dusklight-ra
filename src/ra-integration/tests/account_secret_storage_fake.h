#pragma once

#include "mods/svc/secret_storage.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ACCOUNT_STATE_RECORD_MAX 1040u
#define ACCOUNT_SECRET_STORAGE_FAKE_SLOT_CAPACITY (ACCOUNT_STATE_RECORD_MAX + 1u)

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AccountSecretStorageFake {
    SecretStorageService service;
    ModContext* owner;
    SecretStorageResult get_result;
    SecretStorageResult put_result;
    SecretStorageResult remove_result;
    uint8_t slot[ACCOUNT_SECRET_STORAGE_FAKE_SLOT_CAPACITY];
    size_t slot_size;
    unsigned int get_calls;
    unsigned int free_calls;
    unsigned int put_calls;
    unsigned int remove_calls;
    bool has_slot;
    bool free_wiped;
} AccountSecretStorageFake;

void account_secret_storage_fake_init(AccountSecretStorageFake* fake, ModContext* owner);
void account_secret_storage_fake_destroy(AccountSecretStorageFake* fake);
void account_secret_storage_fake_set_slot(
    AccountSecretStorageFake* fake, const void* data, size_t size);

#ifdef __cplusplus
}
#endif
