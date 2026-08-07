#include "account_secret_storage_fake.h"
#include "account_state.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <thread>
#include <type_traits>

namespace {

using dusk::ra::core::AccountRecord;
using dusk::ra::core::AccountState;
using dusk::ra::core::AccountStateResult;
using dusk::ra::core::AccountView;

static_assert(!std::is_copy_constructible_v<AccountRecord>);
static_assert(!std::is_copy_assignable_v<AccountRecord>);
static_assert(std::is_nothrow_move_constructible_v<AccountRecord>);
static_assert(std::is_nothrow_move_assignable_v<AccountRecord>);

int failures = 0;

void check(bool value, const char* expression, int line) {
  if (!value) {
    std::cerr << "check failed at line " << line << ": " << expression << '\n';
    ++failures;
  }
}

#define CHECK(value) check((value), #value, __LINE__)

alignas(std::max_align_t) std::array<std::uint8_t, 8> context_storage{};
ModContext* const context = reinterpret_cast<ModContext*>(context_storage.data());

bool zeroed(const AccountRecord& record) {
  for (std::uint8_t byte : record.username)
    if (byte != 0) return false;
  for (std::uint8_t byte : record.display_name)
    if (byte != 0) return false;
  for (std::uint8_t byte : record.token)
    if (byte != 0) return false;
  return record.username_size == 0 && record.display_name_size == 0 && record.token_size == 0;
}

AccountRecord record_from(const char* username, const char* display_name, const char* secret) {
  AccountRecord record;
  record.username_size = static_cast<std::uint16_t>(std::strlen(username));
  record.display_name_size = static_cast<std::uint16_t>(std::strlen(display_name));
  record.token_size = static_cast<std::uint16_t>(std::strlen(secret));
  std::memcpy(record.username.data(), username, record.username_size);
  std::memcpy(record.display_name.data(), display_name, record.display_name_size);
  std::memcpy(record.token.data(), secret, record.token_size);
  return record;
}

AccountRecord max_record() {
  AccountRecord record;
  record.username.fill('u');
  record.display_name.fill('d');
  record.token.fill('t');
  record.username_size = AccountRecord::kUsernameMax;
  record.display_name_size = AccountRecord::kDisplayNameMax;
  record.token_size = AccountRecord::kTokenMax;
  return record;
}

void expect_view(AccountState& state, const char* username, const char* display_name,
                 const char* secret) {
  AccountView view;
  CHECK(state.view(&view) == AccountStateResult::Ok);
  CHECK(view.username_size == std::strlen(username));
  CHECK(view.display_name_size == std::strlen(display_name));
  CHECK(view.token_size == std::strlen(secret));
  CHECK(std::memcmp(view.username, username, view.username_size) == 0);
  CHECK(std::memcmp(view.display_name, display_name, view.display_name_size) == 0);
  CHECK(std::memcmp(view.token, secret, view.token_size) == 0);
}

void test_store_schema_load_view_remove() {
  AccountSecretStorageFake fake;
  account_secret_storage_fake_init(&fake, context);
  AccountState state(context, &fake.service);
  CHECK(std::strcmp(AccountState::kModId, "dev.dusklight.ra.core") == 0);
  CHECK(std::strcmp(AccountState::kKey, "account.v1") == 0);

  AccountRecord minimum = record_from("u", "d", "s");
  CHECK(state.store(std::move(minimum)) == AccountStateResult::Ok);
  CHECK(zeroed(minimum));
  CHECK(fake.put_calls == 1);
  CHECK(fake.slot_size == 19);
  CHECK(std::memcmp(fake.slot, "DUSKRA1\0", 8) == 0);
  CHECK(fake.slot[8] == 1 && fake.slot[9] == 0);
  CHECK(fake.slot[10] == 1 && fake.slot[11] == 0);
  CHECK(fake.slot[12] == 1 && fake.slot[13] == 0);
  CHECK(fake.slot[14] == 1 && fake.slot[15] == 0);
  expect_view(state, "u", "d", "s");

  AccountRecord utf8 = record_from("user", "\xc3\xa9", "opaque");
  CHECK(state.store(std::move(utf8)) == AccountStateResult::Ok);
  CHECK(zeroed(utf8));
  CHECK(state.load() == AccountStateResult::Ok);
  expect_view(state, "user", "\xc3\xa9", "opaque");
  CHECK(fake.free_calls == 1);
  CHECK(fake.free_wiped);

  AccountRecord maximum = max_record();
  CHECK(state.store(std::move(maximum)) == AccountStateResult::Ok);
  CHECK(fake.slot_size == ACCOUNT_STATE_RECORD_MAX);
  {
    AccountState reloaded(context, &fake.service);
    CHECK(reloaded.load() == AccountStateResult::Ok);
    AccountView max_view;
    CHECK(reloaded.view(&max_view) == AccountStateResult::Ok);
    CHECK(max_view.username_size == AccountRecord::kUsernameMax);
    CHECK(max_view.display_name_size == AccountRecord::kDisplayNameMax);
    CHECK(max_view.token_size == AccountRecord::kTokenMax);
  }

  CHECK(state.remove() == AccountStateResult::Ok);
  CHECK(fake.remove_calls == 1);
  AccountView max_view;
  CHECK(state.view(&max_view) == AccountStateResult::NotFound);
  CHECK(state.remove() == AccountStateResult::NotFound);
  account_secret_storage_fake_destroy(&fake);
}

void set_valid_slot(AccountSecretStorageFake& fake) {
  AccountState state(context, &fake.service);
  AccountRecord record = record_from("loaded", "display", "secret");
  CHECK(state.store(std::move(record)) == AccountStateResult::Ok);
}

void test_corruption_and_get_ownership() {
  AccountSecretStorageFake fake;
  account_secret_storage_fake_init(&fake, context);
  set_valid_slot(fake);
  std::array<std::uint8_t, ACCOUNT_SECRET_STORAGE_FAKE_SLOT_CAPACITY> valid{};
  std::memcpy(valid.data(), fake.slot, valid.size());
  const std::size_t valid_size = fake.slot_size;

  auto corrupt = [&](std::array<std::uint8_t, ACCOUNT_SECRET_STORAGE_FAKE_SLOT_CAPACITY> bytes,
                     std::size_t size) {
    account_secret_storage_fake_set_slot(&fake, bytes.data(), size);
    AccountState state(context, &fake.service);
    const unsigned int frees = fake.free_calls;
    CHECK(state.load() == AccountStateResult::Corrupt);
    CHECK(fake.free_calls == frees + 1);
    AccountView view;
    CHECK(state.view(&view) == AccountStateResult::NotFound);
  };

  std::array<std::uint8_t, ACCOUNT_SECRET_STORAGE_FAKE_SLOT_CAPACITY> bytes = valid;
  bytes[0] = 'X';
  corrupt(bytes, valid_size);
  bytes = valid;
  bytes[8] = 2;
  corrupt(bytes, valid_size);
  corrupt(valid, valid_size - 1);
  bytes = valid;
  bytes[10] = 0;
  bytes[11] = 0;
  corrupt(bytes, valid_size);
  bytes = valid;
  bytes[10] = 1;
  bytes[11] = 1;
  corrupt(bytes, valid_size);
  bytes = valid;
  bytes[12] = 0;
  bytes[13] = 0;
  corrupt(bytes, valid_size);
  bytes = valid;
  bytes[14] = 0;
  bytes[15] = 0;
  corrupt(bytes, valid_size);
  bytes = valid;
  bytes[16] = 0;
  corrupt(bytes, valid_size);
  bytes = valid;
  bytes[16] = 0xc0;
  corrupt(bytes, valid_size);
  bytes = valid;
  bytes[16 + 6] = 0;
  corrupt(bytes, valid_size);
  bytes = valid;
  bytes[16 + 6] = 0xc0;
  corrupt(bytes, valid_size);
  bytes = valid;
  bytes[16 + 6 + 7] = 0;
  corrupt(bytes, valid_size);
  corrupt(valid, 0);
  corrupt(valid, valid_size + 1);
  corrupt(valid, ACCOUNT_SECRET_STORAGE_FAKE_SLOT_CAPACITY);

  fake.get_result = SECRET_STORAGE_IO_ERROR;
  AccountState failed(context, &fake.service);
  const unsigned int frees = fake.free_calls;
  CHECK(failed.load() == AccountStateResult::IoError);
  CHECK(fake.free_calls == frees);
  account_secret_storage_fake_destroy(&fake);
}

void test_all_result_mappings_and_preservation() {
  constexpr std::array<SecretStorageResult, 8> results{{
      SECRET_STORAGE_OK,
      SECRET_STORAGE_NOT_FOUND,
      SECRET_STORAGE_INVALID_ARGUMENT,
      SECRET_STORAGE_TOO_LARGE,
      SECRET_STORAGE_UNAVAILABLE,
      SECRET_STORAGE_CORRUPT,
      SECRET_STORAGE_KEY_INVALIDATED,
      SECRET_STORAGE_IO_ERROR,
  }};
  constexpr std::array<AccountStateResult, 8> mapped{{
      AccountStateResult::Ok,
      AccountStateResult::NotFound,
      AccountStateResult::InvalidArgument,
      AccountStateResult::TooLarge,
      AccountStateResult::Unavailable,
      AccountStateResult::Corrupt,
      AccountStateResult::KeyInvalidated,
      AccountStateResult::IoError,
  }};

  for (std::size_t index = 0; index < results.size(); ++index) {
    AccountSecretStorageFake fake;
    account_secret_storage_fake_init(&fake, context);
    AccountState state(context, &fake.service);
    AccountRecord initial = record_from("prior", "prior", "prior");
    CHECK(state.store(std::move(initial)) == AccountStateResult::Ok);

    AccountRecord candidate = record_from("next", "next", "next");
    fake.put_result = results[index];
    const unsigned int puts = fake.put_calls;
    CHECK(state.store(std::move(candidate)) == mapped[index]);
    CHECK(fake.put_calls == puts + 1);
    if (results[index] == SECRET_STORAGE_OK) {
      CHECK(zeroed(candidate));
      expect_view(state, "next", "next", "next");
    } else {
      CHECK(!zeroed(candidate));
      expect_view(state, "prior", "prior", "prior");
    }

    fake.get_result = results[index];
    const unsigned int frees = fake.free_calls;
    const AccountStateResult expected_load =
        results[index] == SECRET_STORAGE_OK ? AccountStateResult::Ok : mapped[index];
    CHECK(state.load() == expected_load);
    CHECK(fake.free_calls == frees + (results[index] == SECRET_STORAGE_OK ? 1 : 0));
    if (results[index] != SECRET_STORAGE_OK) {
      AccountView cleared;
      CHECK(state.view(&cleared) == AccountStateResult::NotFound);
    }

    AccountRecord restore = record_from("prior", "prior", "prior");
    fake.put_result = SECRET_STORAGE_OK;
    CHECK(state.store(std::move(restore)) == AccountStateResult::Ok);
    fake.remove_result = results[index];
    const unsigned int removes = fake.remove_calls;
    CHECK(state.remove() == mapped[index]);
    CHECK(fake.remove_calls == removes + 1);
    AccountView view;
    if (results[index] == SECRET_STORAGE_OK || results[index] == SECRET_STORAGE_NOT_FOUND)
      CHECK(state.view(&view) == AccountStateResult::NotFound);
    else
      expect_view(state, "prior", "prior", "prior");
    account_secret_storage_fake_destroy(&fake);
  }
}

void test_input_abi_move_shutdown_and_threads() {
  AccountRecord first = record_from("move", "move", "move");
  AccountRecord second(std::move(first));
  CHECK(zeroed(first));
  AccountRecord third = record_from("other", "other", "other");
  third = std::move(second);
  CHECK(zeroed(second));
  CHECK(!zeroed(third));
  third.clear();
  CHECK(zeroed(third));

  AccountSecretStorageFake fake;
  account_secret_storage_fake_init(&fake, context);
  {
    std::array<std::uint8_t, 2> source{{'a', 'b'}};
    CHECK(fake.service.put(context, "x", source.data(), source.size()) == SECRET_STORAGE_OK);
    source[0] = 'z';
    CHECK(fake.slot[0] == 'a');
    ResourceBuffer buffer = RESOURCE_BUFFER_INIT;
    CHECK(fake.service.get(context, "x", &buffer) == SECRET_STORAGE_OK);
    fake.service.free(nullptr, &buffer);
    CHECK(buffer.data != nullptr);
    buffer.size = 0;
    fake.service.free(context, &buffer);
    CHECK(buffer.data == nullptr);
  }
  {
    AccountState state(context, &fake.service);
    AccountRecord invalid = record_from("valid", "valid", "valid");
    invalid.username[0] = 0;
    const unsigned int put_calls_before_invalid = fake.put_calls;
    CHECK(state.store(std::move(invalid)) == AccountStateResult::InvalidArgument);
    CHECK(fake.put_calls == put_calls_before_invalid);

    const unsigned int get_calls = fake.get_calls;
    const unsigned int put_calls = fake.put_calls;
    const unsigned int free_calls = fake.free_calls;
    const unsigned int remove_calls = fake.remove_calls;
    std::atomic<bool> worker_done{false};
    std::thread worker([&] {
      AccountRecord candidate = record_from("worker", "worker", "worker");
      AccountView view;
      CHECK(state.load() == AccountStateResult::Unavailable);
      CHECK(state.store(std::move(candidate)) == AccountStateResult::Unavailable);
      CHECK(state.remove() == AccountStateResult::Unavailable);
      CHECK(state.view(&view) == AccountStateResult::Unavailable);
      CHECK(state.shutdown() == AccountStateResult::Unavailable);
      worker_done.store(true);
    });
    worker.join();
    CHECK(worker_done.load());
    CHECK(fake.get_calls == get_calls);
    CHECK(fake.put_calls == put_calls);
    CHECK(fake.free_calls == free_calls);
    CHECK(fake.remove_calls == remove_calls);

    const std::size_t persisted_size = fake.slot_size;
    std::array<std::uint8_t, ACCOUNT_SECRET_STORAGE_FAKE_SLOT_CAPACITY> persisted{};
    std::memcpy(persisted.data(), fake.slot, persisted_size);
    CHECK(state.shutdown() == AccountStateResult::Ok);
    CHECK(state.shutdown() == AccountStateResult::Ok);
    CHECK(fake.slot_size == persisted_size);
    CHECK(std::memcmp(fake.slot, persisted.data(), persisted_size) == 0);
    AccountView view;
    CHECK(state.view(&view) == AccountStateResult::Unavailable);
    AccountRecord after_shutdown = record_from("later", "later", "later");
    CHECK(state.store(std::move(after_shutdown)) == AccountStateResult::Unavailable);
    CHECK(!zeroed(after_shutdown));
    CHECK(fake.get_calls == get_calls);
    CHECK(fake.put_calls == put_calls);
    CHECK(fake.free_calls == free_calls);
    CHECK(fake.remove_calls == remove_calls);
  }

  SecretStorageService broken = fake.service;
  broken.get = nullptr;
  AccountState missing_get(context, &broken);
  CHECK(missing_get.load() == AccountStateResult::Unavailable);
  broken = fake.service;
  broken.free = nullptr;
  AccountState missing_free(context, &broken);
  CHECK(missing_free.load() == AccountStateResult::Unavailable);
  broken = fake.service;
  broken.put = nullptr;
  AccountState missing_put(context, &broken);
  CHECK(missing_put.load() == AccountStateResult::Unavailable);
  broken = fake.service;
  broken.remove = nullptr;
  AccountState missing_remove(context, &broken);
  CHECK(missing_remove.load() == AccountStateResult::Unavailable);
  broken = fake.service;
  broken.header.struct_size = sizeof(ServiceHeader);
  AccountState short_abi(context, &broken);
  CHECK(short_abi.load() == AccountStateResult::Unavailable);
  AccountState missing_context(nullptr, &fake.service);
  CHECK(missing_context.load() == AccountStateResult::Unavailable);
  account_secret_storage_fake_destroy(&fake);
}

}  // namespace

int main() {
  test_store_schema_load_view_remove();
  test_corruption_and_get_ownership();
  test_all_result_mappings_and_preservation();
  test_input_abi_move_shutdown_and_threads();
  return failures == 0 ? 0 : 1;
}
