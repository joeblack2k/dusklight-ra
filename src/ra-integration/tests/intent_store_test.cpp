#include "catalog_persistent_storage_fake.h"
#include "intent_store.hpp"
#include "sha256.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using dusk::ra::core::DurableIntent;
using dusk::ra::core::IntentStore;
using dusk::ra::core::IntentStoreIdentity;
using dusk::ra::core::IntentStoreResult;
using dusk::ra::core::IntentStoreView;
using dusk::ra::core::DurableIntentState;
using dusk::ra::core::IntentMappingRevision;

namespace {

alignas(std::max_align_t) std::array<std::uint8_t, 8> context_storage{};
ModContext* const context = reinterpret_cast<ModContext*>(context_storage.data());
int failures = 0;

void check(bool condition, const char* expression, int line) {
  if (!condition) {
    std::cerr << "check failed at line " << line << ": " << expression << '\n';
    ++failures;
  }
}

#define CHECK(expression) check((expression), #expression, __LINE__)

IntentStoreIdentity identity(std::uint8_t marker = 0x31) {
  IntentStoreIdentity value;
  value.account_digest.fill(marker);
  const std::array<char, 32> hash{{'0', '1', '2', '3', '4', '5', '6', '7',
                                   '8', '9', 'a', 'b', 'c', 'd', 'e', 'f',
                                   '0', '1', '2', '3', '4', '5', '6', '7',
                                   '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'}};
  value.game_id = 3934;
  value.game_hash = hash;
  return value;
}

DurableIntent intent(std::uint32_t achievement_id, std::uint8_t marker) {
  DurableIntent value;
  value.achievement_id = achievement_id;
  value.fact_fingerprint.fill(marker);
  value.fact_fingerprint[0] = static_cast<std::uint8_t>(achievement_id);
  value.fact_fingerprint[1] = static_cast<std::uint8_t>(achievement_id >> 8);
  value.fact_time_unix_ms = 1000 + achievement_id;
  value.sequence = achievement_id;
  value.mapping_revision = "1.0.0:abcdef123456:1";
  value.evidence = {static_cast<std::uint8_t>(marker == 0 ? 1 : marker), 'x', 0xc3, 0xa9};
  return value;
}

bool equal(const DurableIntent& left, const DurableIntent& right) {
  return left.achievement_id == right.achievement_id &&
         left.fact_fingerprint == right.fact_fingerprint &&
         left.fact_time_unix_ms == right.fact_time_unix_ms &&
         left.sequence == right.sequence &&
         left.mapping_revision == right.mapping_revision &&
         left.evidence == right.evidence && left.state == right.state;
}

void setup(CatalogPersistentStorageFake& fake, const IntentStoreIdentity& id);

void test_reconciliation_lifecycle() {
  CatalogPersistentStorageFake fake{};
  const auto id = identity();
  setup(fake, id);
  IntentStore store(context, &fake.service, id);
  CHECK(store.load() == IntentStoreResult::NotFound);
  CHECK(store.append_durable(intent(1, 1)) == IntentStoreResult::Ok);
  CHECK(store.append_durable(intent(2, 2)) == IntentStoreResult::Ok);
  CHECK(store.append_durable(intent(3, 3)) == IntentStoreResult::Ok);
  const unsigned int writes = fake.write_calls;
  CHECK(store.reconcile({3}, {{1, "wrong"}, {2, "1.0.0:abcdef123456:1"}}) ==
        IntentStoreResult::Ok);
  IntentStoreView view{};
  CHECK(store.view(&view) == IntentStoreResult::Ok);
  CHECK((*view.intents)[0].state == DurableIntentState::BlockedDefinitionChanged);
  CHECK((*view.intents)[1].state == DurableIntentState::Queued);
  CHECK((*view.intents)[2].state == DurableIntentState::Confirmed);
  CHECK(fake.write_calls == writes + 1);
  {
    IntentStore reload(context, &fake.service, id);
    IntentStoreView reloaded{};
    CHECK(reload.load() == IntentStoreResult::Ok);
    CHECK(reload.view(&reloaded) == IntentStoreResult::Ok &&
          (*reloaded.intents)[0].state == DurableIntentState::BlockedDefinitionChanged &&
          (*reloaded.intents)[1].state == DurableIntentState::Queued &&
          (*reloaded.intents)[2].state == DurableIntentState::Confirmed);
    reload.shutdown();
  }
  const unsigned int invalid_writes = fake.write_calls;
  CHECK(store.reconcile({0}, {}) == IntentStoreResult::InvalidArgument);
  CHECK(store.reconcile({}, {{2, "wrong"}, {2, "wrong"}}) ==
        IntentStoreResult::InvalidArgument);
  CHECK(store.reconcile({}, {{1, "wrong"}, {1, "wrong"}}) ==
        IntentStoreResult::InvalidArgument);
  const unsigned int duplicate_remote_writes = fake.write_calls;
  CHECK(store.reconcile({3, 3}, {}) == IntentStoreResult::InvalidArgument);
  CHECK(fake.write_calls == duplicate_remote_writes);
  std::vector<std::uint32_t> too_many_remote(
      IntentStore::kMaxReconciliationInputs + 1, 1);
  too_many_remote[1] = 2;
  CHECK(store.reconcile(too_many_remote, {}) == IntentStoreResult::TooLarge);
  std::vector<IntentMappingRevision> too_many_mappings(
      IntentStore::kMaxReconciliationInputs + 1, {1, "1.0.0:abcdef123456:1"});
  too_many_mappings[1].achievement_id = 2;
  CHECK(store.reconcile({}, too_many_mappings) == IntentStoreResult::TooLarge);
  CHECK(fake.write_calls == invalid_writes);
  CHECK(store.reconcile({3}, {{2, "1.0.0:abcdef123456:1"}, {1, "wrong"}}) ==
        IntentStoreResult::Ok);
  CHECK(fake.write_calls == writes + 1);
  CHECK(store.reconcile({1, 3}, {}) == IntentStoreResult::Ok);
  CHECK((*view.intents)[0].state == DurableIntentState::Confirmed);
  CHECK((*view.intents)[2].state == DurableIntentState::Confirmed);
  const std::vector<std::uint8_t> stable_bytes(fake.slot, fake.slot + fake.slot_size);
  fake.write_result = PERSISTENT_STORAGE_IO_ERROR;
  const auto before_states = std::array<DurableIntentState, 3>{
      (*view.intents)[0].state, (*view.intents)[1].state, (*view.intents)[2].state};
  CHECK(store.reconcile({}, {{2, "1.0.0:abcdef123456:1"}}) == IntentStoreResult::IoError);
  CHECK((*view.intents)[0].state == before_states[0] &&
        (*view.intents)[1].state == before_states[1] &&
        (*view.intents)[2].state == before_states[2]);
  CHECK(stable_bytes == std::vector<std::uint8_t>(fake.slot, fake.slot + fake.slot_size));
  fake.write_result = PERSISTENT_STORAGE_OK;
  IntentStore reload(context, &fake.service, id);
  CHECK(reload.load() == IntentStoreResult::Ok);
  IntentStoreView reloaded{};
  CHECK(reload.view(&reloaded) == IntentStoreResult::Ok &&
        (*reloaded.intents)[0].state == DurableIntentState::Confirmed &&
        (*reloaded.intents)[1].state == DurableIntentState::BlockedDefinitionChanged &&
        (*reloaded.intents)[2].state == DurableIntentState::Confirmed);
  reload.shutdown();
  store.shutdown();
  catalog_persistent_storage_fake_destroy(&fake);
}

void test_durable_confirmation() {
  CatalogPersistentStorageFake fake{};
  const auto id = identity();
  setup(fake, id);
  IntentStore store(context, &fake.service, id);

  CHECK(store.confirm_durable(1, 1) == IntentStoreResult::Unavailable);
  CHECK(store.load() == IntentStoreResult::NotFound);
  CHECK(store.confirm_durable(0, 1) == IntentStoreResult::InvalidArgument);
  CHECK(store.confirm_durable(1, 0) == IntentStoreResult::InvalidArgument);
  CHECK(store.confirm_durable(99, 99) == IntentStoreResult::NotFound);
  CHECK(store.append_durable(intent(1, 1)) == IntentStoreResult::Ok);
  CHECK(store.append_durable(intent(2, 2)) == IntentStoreResult::Ok);

  IntentStoreView view{};
  CHECK(store.view(&view) == IntentStoreResult::Ok);
  CHECK(view.generation == 2);
  CHECK(store.confirm_durable(1, 999) == IntentStoreResult::InvalidArgument);

  IntentStoreResult thread_result = IntentStoreResult::Ok;
  std::thread wrong_thread(
      [&] { thread_result = store.confirm_durable(1, 1); });
  wrong_thread.join();
  CHECK(thread_result == IntentStoreResult::Unavailable);

  const std::vector<std::uint8_t> stable_bytes(fake.slot,
                                               fake.slot + fake.slot_size);
  fake.write_result = PERSISTENT_STORAGE_IO_ERROR;
  CHECK(store.confirm_durable(1, 1) == IntentStoreResult::IoError);
  CHECK(store.view(&view) == IntentStoreResult::Ok &&
        (*view.intents)[0].state == DurableIntentState::Queued &&
        view.generation == 2);
  CHECK(stable_bytes ==
        std::vector<std::uint8_t>(fake.slot, fake.slot + fake.slot_size));

  fake.write_result = PERSISTENT_STORAGE_OK;
  CHECK(store.confirm_durable(1, 1) == IntentStoreResult::Ok);
  CHECK(store.view(&view) == IntentStoreResult::Ok &&
        (*view.intents)[0].state == DurableIntentState::Confirmed &&
        (*view.intents)[1].state == DurableIntentState::Queued &&
        view.generation == 2);
  CHECK(store.confirm_durable(1, 1) == IntentStoreResult::InvalidArgument);

  {
    IntentStore reload(context, &fake.service, id);
    IntentStoreView reloaded{};
    CHECK(reload.load() == IntentStoreResult::Ok);
    CHECK(reload.view(&reloaded) == IntentStoreResult::Ok &&
          reloaded.generation == 2 &&
          (*reloaded.intents)[0].state == DurableIntentState::Confirmed &&
          (*reloaded.intents)[1].state == DurableIntentState::Queued);
    reload.shutdown();
  }

  CHECK(store.reconcile({}, {}) == IntentStoreResult::Ok);
  CHECK(store.view(&view) == IntentStoreResult::Ok &&
        (*view.intents)[1].state ==
            DurableIntentState::BlockedDefinitionChanged);
  CHECK(store.confirm_durable(2, 2) == IntentStoreResult::InvalidArgument);
  CHECK(store.shutdown() == IntentStoreResult::Ok);
  CHECK(store.confirm_durable(2, 2) == IntentStoreResult::Unavailable);
  catalog_persistent_storage_fake_destroy(&fake);
}

void setup(CatalogPersistentStorageFake& fake, const IntentStoreIdentity& id) {
  CHECK(catalog_persistent_storage_fake_init(&fake, context));
  const std::string path = IntentStore::path_for(id);
  CHECK(catalog_persistent_storage_fake_set_expected_path(&fake, path.c_str()));
}

void test_basic_transaction_and_reload() {
  CatalogPersistentStorageFake fake{};
  const auto id = identity();
  setup(fake, id);
  IntentStore store(context, &fake.service, id);
  IntentStoreView view{};

  CHECK(store.view(&view) == IntentStoreResult::Unavailable);
  CHECK(store.append_durable(intent(1, 1)) == IntentStoreResult::Unavailable);
  CHECK(store.load() == IntentStoreResult::NotFound);
  CHECK(store.view(&view) == IntentStoreResult::Ok);
  CHECK(view.intents->empty() && view.generation == 0);
  CHECK(fake.expected_path[0] == 'i');
  CHECK(std::string(fake.expected_path) ==
        "intents/3131313131313131313131313131313131313131313131313131313131313131/"
        "3934-0123456789abcdef0123456789abcdef.v1");

  const DurableIntent first = intent(1, 1);
  const DurableIntent second = intent(2, 2);
  CHECK(store.append_durable(first) == IntentStoreResult::Ok);
  CHECK(store.view(&view) == IntentStoreResult::Ok);
  CHECK(view.generation == 1 && view.intents->size() == 1 &&
        equal(view.intents->front(), first));
  const std::vector<std::uint8_t> first_bytes(fake.slot, fake.slot + fake.slot_size);
  CHECK(store.append_durable(second) == IntentStoreResult::Ok);
  CHECK(store.view(&view) == IntentStoreResult::Ok);
  CHECK(view.generation == 2 && view.intents->size() == 2);
  const std::vector<std::uint8_t> durable_bytes(fake.slot, fake.slot + fake.slot_size);
  const std::string username = "username";
  const std::string token = "token";
  CHECK(std::search(durable_bytes.begin(), durable_bytes.end(), username.begin(),
                    username.end()) == durable_bytes.end());
  CHECK(std::search(durable_bytes.begin(), durable_bytes.end(), token.begin(),
                    token.end()) == durable_bytes.end());

  IntentStore reload(context, &fake.service, id);
  CHECK(reload.load() == IntentStoreResult::Ok);
  CHECK(reload.view(&view) == IntentStoreResult::Ok);
  CHECK(view.generation == 2 && view.intents->size() == 2);
  CHECK(equal((*view.intents)[0], first) && equal((*view.intents)[1], second));
  CHECK(first_bytes != durable_bytes && durable_bytes == std::vector<std::uint8_t>(fake.slot, fake.slot + fake.slot_size));

  fake.write_result = PERSISTENT_STORAGE_IO_ERROR;
  CHECK(store.append_durable(intent(3, 3)) == IntentStoreResult::IoError);
  CHECK(store.view(&view) == IntentStoreResult::Ok);
  CHECK(view.generation == 2 && view.intents->size() == 2);
  CHECK(durable_bytes == std::vector<std::uint8_t>(fake.slot, fake.slot + fake.slot_size));
  const std::array<std::pair<PersistentStorageResult, IntentStoreResult>, 5>
      write_failures{{
          {PERSISTENT_STORAGE_INVALID_ARGUMENT, IntentStoreResult::InvalidArgument},
          {PERSISTENT_STORAGE_TOO_LARGE, IntentStoreResult::TooLarge},
          {PERSISTENT_STORAGE_QUOTA_EXCEEDED, IntentStoreResult::QuotaExceeded},
          {PERSISTENT_STORAGE_CORRUPT, IntentStoreResult::Corrupt},
          {PERSISTENT_STORAGE_IO_ERROR, IntentStoreResult::IoError},
  }};
  for (std::size_t index = 0; index < write_failures.size(); ++index) {
    fake.write_result = write_failures[index].first;
    const auto result = store.append_durable(intent(20 + index, 20 + index));
    CHECK(result == write_failures[index].second);
    CHECK(store.view(&view) == IntentStoreResult::Ok && view.generation == 2 &&
          view.intents->size() == 2);
    CHECK(durable_bytes == std::vector<std::uint8_t>(fake.slot, fake.slot + fake.slot_size));
  }
  fake.write_result = PERSISTENT_STORAGE_OK;
  CHECK(store.shutdown() == IntentStoreResult::Ok);
  CHECK(store.view(&view) == IntentStoreResult::Unavailable);
  reload.shutdown();
  catalog_persistent_storage_fake_destroy(&fake);
}

void test_duplicates_and_identity() {
  CatalogPersistentStorageFake fake{};
  const auto id = identity();
  setup(fake, id);
  IntentStore store(context, &fake.service, id);
  CHECK(store.load() == IntentStoreResult::NotFound);
  CHECK(store.append_durable(intent(10, 10)) == IntentStoreResult::Ok);
  CHECK(store.append_durable(intent(10, 11)) == IntentStoreResult::DuplicateAchievement);
  DurableIntent duplicate_fingerprint = intent(11, 10);
  duplicate_fingerprint.fact_fingerprint = intent(10, 10).fact_fingerprint;
  CHECK(store.append_durable(duplicate_fingerprint) == IntentStoreResult::DuplicateFingerprint);
  CHECK(store.append_durable(intent(11, 11)) == IntentStoreResult::Ok);
  IntentStore reload(context, &fake.service, id);
  CHECK(reload.load() == IntentStoreResult::Ok);
  CHECK(reload.append_durable(intent(10, 12)) == IntentStoreResult::DuplicateAchievement);
  duplicate_fingerprint = intent(12, 10);
  duplicate_fingerprint.fact_fingerprint = intent(10, 10).fact_fingerprint;
  CHECK(reload.append_durable(duplicate_fingerprint) == IntentStoreResult::DuplicateFingerprint);

  for (auto bad : {IntentStoreIdentity{{}, 3934, id.game_hash},
                   IntentStoreIdentity{id.account_digest, 0, id.game_hash}}) {
    IntentStore invalid(context, &fake.service, bad);
    CHECK(invalid.load() == IntentStoreResult::Unavailable);
  }
  auto bad_hash = id;
  bad_hash.game_hash[0] = 'A';
  CHECK(IntentStore(context, &fake.service, bad_hash).load() == IntentStoreResult::Unavailable);
  bad_hash = id;
  bad_hash.game_hash[0] = 'g';
  CHECK(IntentStore(context, &fake.service, bad_hash).load() == IntentStoreResult::Unavailable);
  reload.shutdown();
  store.shutdown();
  catalog_persistent_storage_fake_destroy(&fake);
}

void test_account_scoped_game_isolation() {
  const IntentStoreIdentity first_identity = identity();
  IntentStoreIdentity second_identity = first_identity;
  second_identity.game_id = 3935;
  second_identity.game_hash[31] = 'e';

  const std::string first_path = IntentStore::path_for(first_identity);
  const std::string second_path = IntentStore::path_for(second_identity);
  CHECK(first_path != second_path);
  CHECK(first_path.size() <= PERSISTENT_STORAGE_PATH_MAX_SIZE);
  CHECK(second_path.size() <= PERSISTENT_STORAGE_PATH_MAX_SIZE);
  CHECK(first_path.find('/', 8) - 8 <= PERSISTENT_STORAGE_SEGMENT_MAX_SIZE);
  CHECK(first_path.size() - first_path.rfind('/') - 1 <=
        PERSISTENT_STORAGE_SEGMENT_MAX_SIZE);
  CHECK(second_path.find('/', 8) - 8 <= PERSISTENT_STORAGE_SEGMENT_MAX_SIZE);
  CHECK(second_path.size() - second_path.rfind('/') - 1 <=
        PERSISTENT_STORAGE_SEGMENT_MAX_SIZE);
  CHECK(first_path.substr(8, 64) == second_path.substr(8, 64));
  CHECK(first_path.find("/3934-0123456789abcdef0123456789abcdef.v1") !=
        std::string::npos);
  CHECK(second_path.find("/3935-0123456789abcdef0123456789abcdee.v1") !=
        std::string::npos);

  const DurableIntent first_record = intent(101, 41);
  const DurableIntent second_record = intent(202, 42);
  std::vector<std::uint8_t> first_backing;
  std::vector<std::uint8_t> second_backing;

  {
    CatalogPersistentStorageFake fake{};
    setup(fake, first_identity);
    IntentStore store(context, &fake.service, first_identity);
    CHECK(store.load() == IntentStoreResult::NotFound);
    CHECK(store.append_durable(first_record) == IntentStoreResult::Ok);
    first_backing.assign(fake.slot, fake.slot + fake.slot_size);
    store.shutdown();
    catalog_persistent_storage_fake_destroy(&fake);
  }
  {
    CatalogPersistentStorageFake fake{};
    setup(fake, second_identity);
    IntentStore store(context, &fake.service, second_identity);
    CHECK(store.load() == IntentStoreResult::NotFound);
    CHECK(store.append_durable(second_record) == IntentStoreResult::Ok);
    second_backing.assign(fake.slot, fake.slot + fake.slot_size);
    store.shutdown();
    catalog_persistent_storage_fake_destroy(&fake);
  }
  CHECK(first_backing != second_backing);

  {
    CatalogPersistentStorageFake fake{};
    setup(fake, first_identity);
    CHECK(catalog_persistent_storage_fake_set_slot(
        &fake, first_backing.data(), first_backing.size()));
    IntentStore reload(context, &fake.service, first_identity);
    IntentStoreView view{};
    CHECK(reload.load() == IntentStoreResult::Ok);
    CHECK(reload.view(&view) == IntentStoreResult::Ok);
    CHECK(view.intents->size() == 1 && equal(view.intents->front(), first_record));
    reload.shutdown();
    catalog_persistent_storage_fake_destroy(&fake);
  }
  {
    CatalogPersistentStorageFake fake{};
    setup(fake, second_identity);
    CHECK(catalog_persistent_storage_fake_set_slot(
        &fake, second_backing.data(), second_backing.size()));
    IntentStore reload(context, &fake.service, second_identity);
    IntentStoreView view{};
    CHECK(reload.load() == IntentStoreResult::Ok);
    CHECK(reload.view(&view) == IntentStoreResult::Ok);
    CHECK(view.intents->size() == 1 && equal(view.intents->front(), second_record));
    reload.shutdown();
    catalog_persistent_storage_fake_destroy(&fake);
  }
}

void test_invalid_intents_and_boundaries() {
  CatalogPersistentStorageFake fake{};
  const auto id = identity();
  setup(fake, id);
  IntentStore store(context, &fake.service, id);
  CHECK(store.load() == IntentStoreResult::NotFound);
  for (const DurableIntentState state :
       {DurableIntentState::Confirmed, DurableIntentState::BlockedDefinitionChanged}) {
    DurableIntent candidate = intent(99, 99);
    candidate.state = state;
    const unsigned int writes = fake.write_calls;
    IntentStoreView before{};
    CHECK(store.view(&before) == IntentStoreResult::Ok &&
          before.intents->empty() && before.generation == 0);
    CHECK(store.append_durable(candidate) == IntentStoreResult::InvalidArgument);
    IntentStoreView after{};
    CHECK(store.view(&after) == IntentStoreResult::Ok &&
          after.intents->empty() && after.generation == 0 &&
          fake.write_calls == writes);
  }
  DurableIntent value = intent(1, 1);
  auto invalid = [&](DurableIntent candidate) {
    CHECK(store.append_durable(candidate) == IntentStoreResult::InvalidArgument);
  };
  value.achievement_id = 0; invalid(value); value = intent(1, 1);
  value.fact_fingerprint.fill(0); invalid(value); value = intent(1, 1);
  value.fact_time_unix_ms = 0; invalid(value); value = intent(1, 1);
  value.sequence = 0; invalid(value); value = intent(1, 1);
  value.mapping_revision.clear(); invalid(value); value = intent(1, 1);
  value.mapping_revision.assign(IntentStore::kMaxMappingRevision + 1, 'x');
  CHECK(store.append_durable(value) == IntentStoreResult::TooLarge);
  value = intent(1, 1);
  value.mapping_revision = "1/2"; invalid(value); value = intent(1, 1);
  value.evidence.clear(); invalid(value); value = intent(1, 1);
  value.evidence = {0}; invalid(value); value = intent(1, 1);
  value.evidence = {0xe0, 0x80, 0x80}; invalid(value); value = intent(1, 1);
  value.evidence = {0xed, 0xa0, 0x80}; invalid(value); value = intent(1, 1);
  value.evidence = {0xf4, 0x90, 0x80, 0x80}; invalid(value); value = intent(1, 1);
  value.evidence = {0xc3}; invalid(value); value = intent(1, 1);
  value.evidence.assign(IntentStore::kMaxEvidence + 1, 'x');
  CHECK(store.append_durable(value) == IntentStoreResult::TooLarge);
  value = intent(1, 1);
  CHECK(store.append_durable(value) == IntentStoreResult::Ok);
  for (std::uint32_t index = 2; index <= IntentStore::kMaxIntents; ++index) {
    const auto result =
        store.append_durable(intent(index, static_cast<std::uint8_t>((index % 126) + 1)));
    if (result != IntentStoreResult::Ok) {
      std::cerr << "max-count append failed at " << index << " result "
                << static_cast<int>(result) << '\n';
    }
    CHECK(result == IntentStoreResult::Ok);
  }
  CHECK(store.append_durable(intent(257, 1)) == IntentStoreResult::TooLarge);
  store.shutdown();
  catalog_persistent_storage_fake_destroy(&fake);
}

void test_service_and_thread_boundaries() {
  CatalogPersistentStorageFake fake{};
  const auto id = identity();
  setup(fake, id);
  IntentStore store(context, &fake.service, id);
  bool present = false;
  CHECK(store.view(nullptr) == IntentStoreResult::InvalidArgument);
  CHECK(store.contains_achievement(1, nullptr) == IntentStoreResult::InvalidArgument);
  CHECK(store.contains_fingerprint(id.account_digest, nullptr) == IntentStoreResult::InvalidArgument);
  CHECK(store.load() == IntentStoreResult::NotFound);
  CHECK(store.contains_achievement(1, &present) == IntentStoreResult::Ok && !present);

  fake.read_result = PERSISTENT_STORAGE_INVALID_ARGUMENT;
  CHECK(store.load() == IntentStoreResult::InvalidArgument);
  fake.read_result = PERSISTENT_STORAGE_TOO_LARGE;
  CHECK(store.load() == IntentStoreResult::TooLarge);
  fake.read_result = PERSISTENT_STORAGE_QUOTA_EXCEEDED;
  CHECK(store.load() == IntentStoreResult::QuotaExceeded);
  fake.read_result = PERSISTENT_STORAGE_CORRUPT;
  CHECK(store.load() == IntentStoreResult::Corrupt);
  fake.read_result = PERSISTENT_STORAGE_IO_ERROR;
  CHECK(store.load() == IntentStoreResult::IoError);
  fake.read_result = PERSISTENT_STORAGE_OK;
  PersistentStorageService saved_service = fake.service;
  fake.service.header.major_version = 2;
  CHECK(IntentStore(context, &fake.service, id).load() == IntentStoreResult::Unavailable);
  fake.service = saved_service;
  fake.service.header.struct_size = sizeof(PersistentStorageService) - 1;
  CHECK(IntentStore(context, &fake.service, id).load() == IntentStoreResult::Unavailable);
  fake.service = saved_service;
  fake.service.header.minor_version = 255;
  CHECK(IntentStore(context, &fake.service, id).load() == IntentStoreResult::NotFound);
  fake.service = saved_service;
  fake.service.read = nullptr;
  CHECK(IntentStore(context, &fake.service, id).load() == IntentStoreResult::Unavailable);
  fake.service = saved_service;
  fake.service.free = nullptr;
  CHECK(IntentStore(context, &fake.service, id).load() == IntentStoreResult::Unavailable);
  fake.service = saved_service;
  fake.service.write = nullptr;
  CHECK(IntentStore(context, &fake.service, id).load() == IntentStoreResult::Unavailable);
  fake.service = saved_service;
  CHECK(IntentStore(nullptr, &fake.service, id).load() == IntentStoreResult::Unavailable);
  ModContext* saved_owner = fake.owner;
  fake.owner = reinterpret_cast<ModContext*>(context_storage.data() + 1);
  CHECK(store.load() == IntentStoreResult::InvalidArgument);
  fake.owner = saved_owner;

  std::thread worker([&] {
    IntentStoreView view{};
    CHECK(store.load() == IntentStoreResult::Unavailable);
    CHECK(store.append_durable(intent(2, 2)) == IntentStoreResult::Unavailable);
    CHECK(store.view(&view) == IntentStoreResult::Unavailable);
    CHECK(store.shutdown() == IntentStoreResult::Unavailable);
  });
  worker.join();
  CHECK(store.shutdown() == IntentStoreResult::Ok);
  catalog_persistent_storage_fake_destroy(&fake);
}

void test_deterministic_serialization() {
  const auto id = identity();
  const DurableIntent first = intent(1, 1);
  const DurableIntent second = intent(2, 2);
  std::vector<std::uint8_t> expected;

  for (int run = 0; run < 2; ++run) {
    CatalogPersistentStorageFake fake{};
    setup(fake, id);
    IntentStore store(context, &fake.service, id);
    CHECK(store.load() == IntentStoreResult::NotFound);
    CHECK(store.append_durable(first) == IntentStoreResult::Ok);
    CHECK(store.append_durable(second) == IntentStoreResult::Ok);
    const std::vector<std::uint8_t> encoded(fake.slot, fake.slot + fake.slot_size);
    if (run == 0) {
      expected = encoded;
    } else {
      CHECK(encoded == expected);
    }
    store.shutdown();
    catalog_persistent_storage_fake_destroy(&fake);
  }
}

void test_read_validation_and_buffer_cleanup() {
  CatalogPersistentStorageFake fake{};
  const auto id = identity();
  setup(fake, id);
  IntentStore store(context, &fake.service, id);
  CHECK(store.load() == IntentStoreResult::NotFound);
  CHECK(store.append_durable(intent(1, 1)) == IntentStoreResult::Ok);
  CHECK(store.append_durable(intent(2, 2)) == IntentStoreResult::Ok);
  const std::vector<std::uint8_t> valid(fake.slot, fake.slot + fake.slot_size);
  auto corrupt = [&](std::size_t offset, std::uint8_t value) {
    const std::size_t free_before = fake.free_calls;
    CHECK(catalog_persistent_storage_fake_set_slot(&fake, valid.data(), valid.size()));
    fake.slot[offset] ^= value;
    IntentStore candidate(context, &fake.service, id);
    CHECK(candidate.load() == IntentStoreResult::Corrupt);
    CHECK(fake.remove_calls == 0 && fake.free_calls == free_before + 1 &&
          fake.free_wiped);
  };
  corrupt(0, 1);
  corrupt(8, 1);
  corrupt(12, 1);
  corrupt(16, 1);
  corrupt(48, 1);
  corrupt(52, 1);
  corrupt(60, 1);
  corrupt(100, 1);

  auto put16 = [](std::vector<std::uint8_t>& bytes, std::size_t offset,
                  std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1] = static_cast<std::uint8_t>(value >> 8);
  };
  auto put32 = [](std::vector<std::uint8_t>& bytes, std::size_t offset,
                  std::uint32_t value) {
    for (int index = 0; index < 4; ++index) {
      bytes[offset + index] = static_cast<std::uint8_t>(value >> (index * 8));
    }
  };
  auto put64 = [](std::vector<std::uint8_t>& bytes, std::size_t offset,
                  std::uint64_t value) {
    for (int index = 0; index < 8; ++index) {
      bytes[offset + index] = static_cast<std::uint8_t>(value >> (index * 8));
    }
  };
  int semantic_case = 0;
  auto semantic_corrupt = [&](std::vector<std::uint8_t> bytes) {
    ++semantic_case;
    const auto checksum =
        dusk::ra::core::sha256(bytes.data() + 132, bytes.size() - 132);
    std::memcpy(bytes.data() + 100, checksum.data(), checksum.size());
    CHECK(catalog_persistent_storage_fake_set_slot(&fake, bytes.data(), bytes.size()));
    IntentStore candidate(context, &fake.service, id);
    if (candidate.load() != IntentStoreResult::Corrupt) {
      std::cerr << "semantic corruption case did not reject: " << semantic_case << '\n';
      ++failures;
    }
    CHECK(fake.remove_calls == 0);
  };
  {
    auto bytes = valid;
    put16(bytes, 10, 131);
    semantic_corrupt(bytes);
    bytes = valid;
    put64(bytes, 84, 0);
    semantic_corrupt(bytes);
    bytes = valid;
    put64(bytes, 84, 3);
    semantic_corrupt(bytes);
    bytes = valid;
    put32(bytes, 92, 1);
    semantic_corrupt(bytes);
    bytes = valid;
    put64(bytes, 84, IntentStore::kMaxIntents + 1);
    put32(bytes, 92, IntentStore::kMaxIntents + 1);
    semantic_corrupt(bytes);
    bytes = valid;
    put32(bytes, 96, 1);
    semantic_corrupt(bytes);
    bytes = valid;
    bytes[190] = 3;
    semantic_corrupt(bytes);
    bytes = valid;
    bytes[191] = 1;
    semantic_corrupt(bytes);
    bytes = valid;
    put16(bytes, 184, 0);
    semantic_corrupt(bytes);
    bytes = valid;
    put32(bytes, 186, 0);
    semantic_corrupt(bytes);
    bytes = valid;
    bytes[194] = '/';
    semantic_corrupt(bytes);
    bytes = valid;
    bytes[194 + 19] = 0;
    semantic_corrupt(bytes);
    bytes = valid;
    bytes[194 + 19 + 4] = 0xff;
    semantic_corrupt(bytes);
    bytes = valid;
    put32(bytes, 218, 1);
    semantic_corrupt(bytes);
    bytes = valid;
    std::memcpy(bytes.data() + 222, bytes.data() + 136, 32);
    semantic_corrupt(bytes);
  }
  CHECK(catalog_persistent_storage_fake_set_slot(&fake, valid.data(), valid.size() - 1));
  IntentStore truncated(context, &fake.service, id);
  CHECK(truncated.load() == IntentStoreResult::Corrupt);
  CHECK(catalog_persistent_storage_fake_set_slot(&fake, valid.data(), valid.size()));
  fake.slot_size = valid.size() + 1;
  fake.has_slot = true;
  fake.slot[valid.size()] = 0;
  IntentStore trailing(context, &fake.service, id);
  CHECK(trailing.load() == IntentStoreResult::Corrupt);

  CHECK(catalog_persistent_storage_fake_set_slot(&fake, valid.data(), valid.size()));
  IntentStore preserved(context, &fake.service, id);
  CHECK(preserved.load() == IntentStoreResult::Ok);
  IntentStoreView view{};
  CHECK(preserved.view(&view) == IntentStoreResult::Ok && view.generation == 2);
  fake.slot[0] ^= 1;
  CHECK(preserved.load() == IntentStoreResult::Corrupt);
  CHECK(preserved.view(&view) == IntentStoreResult::Ok && view.generation == 2 &&
        view.intents->size() == 2);
  preserved.shutdown();
  store.shutdown();
  catalog_persistent_storage_fake_destroy(&fake);
}

}  // namespace

int main() {
  test_basic_transaction_and_reload();
  test_duplicates_and_identity();
  test_account_scoped_game_isolation();
  test_invalid_intents_and_boundaries();
  test_service_and_thread_boundaries();
  test_deterministic_serialization();
  test_read_validation_and_buffer_cleanup();
  test_reconciliation_lifecycle();
  test_durable_confirmation();
  return failures;
}
