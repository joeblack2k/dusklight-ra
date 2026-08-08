#include "account_secret_storage_fake.h"
#include "catalog_persistent_storage_fake.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#define private public
#include "session_core.hpp"
#undef private

#include "account_state.hpp"
#include "catalog_state.hpp"
#include "mapping_definition_gate.hpp"
#include "protocol/catalog_protocol.hpp"
#include "session_orchestrator.hpp"

namespace {

using dusk::ra::core::AccountRecord;
using dusk::ra::core::AccountState;
using dusk::ra::core::AccountStateResult;
using dusk::ra::core::CatalogSnapshot;
using dusk::ra::core::CatalogSource;
using dusk::ra::core::CatalogState;
using dusk::ra::core::CatalogStateResult;
using dusk::ra::core::CatalogTransportResult;
using dusk::ra::core::MappingDefinition;
using dusk::ra::core::MappingDefinitionStatus;
using dusk::ra::core::OrchestratorBeginResult;
using dusk::ra::core::OrchestratorPumpResult;
using dusk::ra::core::SessionCore;
using dusk::ra::core::SessionOrchestrator;
using dusk::ra::core::SessionState;
using dusk::ra::core::protocol::CatalogProtocolResult;
using dusk::ra::core::protocol::GameView;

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

constexpr GameView kGame{3934, "0d02d0c796d09d6df9109ffba0dca877"};
constexpr const char* kStartSessionResponse =
    "{\"Success\":true,\"Unlocks\":[{\"ID\":2,\"When\":1}],\"HardcoreUnlocks\":[]}";

std::string fixture() {
  const std::filesystem::path path = "tests/fixtures/ra-game-sets.json";
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

CatalogSnapshot parsed_fixture() {
  CatalogSnapshot snapshot;
  const std::string body = fixture();
  CHECK(!body.empty());
  CHECK(dusk::ra::core::protocol::parse_fetch_game_sets_response(200, body, snapshot) ==
        CatalogProtocolResult::Ok);
  return snapshot;
}

const dusk::ra::core::CatalogAchievement& achievement(const CatalogSnapshot& snapshot,
                                                      std::uint32_t id) {
  for (const auto& set : snapshot.sets)
    for (const auto& item : set.achievements)
      if (item.id == id) return item;
  std::abort();
}

MappingDefinition matched_mapping(const CatalogSnapshot& snapshot, std::uint32_t id = 101) {
  return {id, achievement(snapshot, id).definition_digest};
}

void store_account(AccountState& account) {
  AccountRecord record;
  constexpr char username[] = "synthetic-user";
  constexpr char display_name[] = "Synthetic User";
  constexpr char token[] = "synthetic-token";
  std::memcpy(record.username.data(), username, sizeof(username) - 1);
  std::memcpy(record.display_name.data(), display_name, sizeof(display_name) - 1);
  std::memcpy(record.token.data(), token, sizeof(token) - 1);
  record.username_size = sizeof(username) - 1;
  record.display_name_size = sizeof(display_name) - 1;
  record.token_size = sizeof(token) - 1;
  CHECK(account.store(std::move(record)) == AccountStateResult::Ok);
}

struct Harness {
  AccountSecretStorageFake account_fake{};
  CatalogPersistentStorageFake catalog_fake{};
  SessionCore session;
  AccountState account;
  CatalogState catalog;
  std::unique_ptr<SessionOrchestrator> orchestrator;

  Harness()
      : account(context, &account_fake.service), catalog(context, &catalog_fake.service) {
    account_secret_storage_fake_init(&account_fake, context);
    CHECK(catalog_persistent_storage_fake_init(&catalog_fake, context));
  }

  ~Harness() {
    orchestrator.reset();
    catalog_persistent_storage_fake_destroy(&catalog_fake);
    account_secret_storage_fake_destroy(&account_fake);
  }

  void prepare(std::vector<MappingDefinition> mappings, bool with_account = true) {
    if (with_account) store_account(account);
    CHECK(session.enable());
    CHECK(session.begin_hashing_disc());
    CHECK(session.require_authentication());
    orchestrator = std::make_unique<SessionOrchestrator>(session, account, catalog,
                                                          std::move(mappings));
  }

  std::uint64_t begin() {
    const auto outcome = orchestrator->begin(kGame);
    CHECK(outcome.result == OrchestratorBeginResult::RequestReady);
    CHECK(outcome.catalog.has_value());
    if (!outcome.catalog) return 0;
    CHECK(outcome.catalog->request.url == "https://retroachievements.org/dorequest.php");
    CHECK(dusk::ra::core::protocol::valid_fetch_game_sets_post_data(
        outcome.catalog->request.post_data));
    return outcome.catalog->generation;
  }
};

void test_fresh_paths() {
  const CatalogSnapshot snapshot = parsed_fixture();
  Harness harness;
  harness.prepare({matched_mapping(snapshot)});
  const std::uint64_t generation = harness.begin();
  const std::string body = fixture();
  CHECK(harness.orchestrator->post_catalog_completion(
      generation, CatalogTransportResult::Response, 200, body));
  auto outcome = harness.orchestrator->pump();
  CHECK(outcome.result == OrchestratorPumpResult::StartSessionReady);
  CHECK(outcome.start_session.has_value());
  if (outcome.start_session) {
    CHECK(outcome.start_session->generation == generation + 1);
    harness.session.post_start_session_completion(outcome.start_session->generation, 200,
                                                  kStartSessionResponse);
    CHECK(harness.orchestrator->pump().result == OrchestratorPumpResult::SessionAdvanced);
  }
  CHECK(harness.session.snapshot().state == SessionState::Active);
  CHECK(harness.orchestrator->snapshot().catalog_source == CatalogSource::Fresh);
  CHECK((harness.orchestrator->snapshot().mapping_statuses ==
         std::vector<MappingDefinitionStatus>{MappingDefinitionStatus::Matched}));

  Harness statuses;
  MappingDefinition changed = matched_mapping(snapshot, 202);
  changed.expected_digest[0] ^= 1;
  statuses.prepare({matched_mapping(snapshot), {999, {}}, changed});
  const std::uint64_t status_generation = statuses.begin();
  CHECK(statuses.orchestrator->post_catalog_completion(
      status_generation, CatalogTransportResult::Response, 200, body));
  CHECK(statuses.orchestrator->pump().result == OrchestratorPumpResult::StartSessionReady);
  CHECK((statuses.orchestrator->snapshot().mapping_statuses ==
         std::vector<MappingDefinitionStatus>{MappingDefinitionStatus::Matched,
                                               MappingDefinitionStatus::Missing,
                                               MappingDefinitionStatus::Changed}));
}

void test_blocked_fresh_paths() {
  const CatalogSnapshot snapshot = parsed_fixture();
  const std::string body = fixture();

  Harness duplicate;
  const MappingDefinition matching = matched_mapping(snapshot);
  duplicate.prepare({matching, matching});
  const std::uint64_t duplicate_generation = duplicate.begin();
  CHECK(duplicate.orchestrator->post_catalog_completion(
      duplicate_generation, CatalogTransportResult::Response, 200, body));
  CHECK(duplicate.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
  CHECK(duplicate.session.snapshot().state == SessionState::Blocked);

  Harness non_core;
  non_core.prepare({matched_mapping(snapshot, 303)});
  const std::uint64_t non_core_generation = non_core.begin();
  CHECK(non_core.orchestrator->post_catalog_completion(
      non_core_generation, CatalogTransportResult::Response, 200, body));
  CHECK(non_core.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
  CHECK(non_core.session.snapshot().state == SessionState::Blocked);

  Harness store_failure;
  store_failure.prepare({matched_mapping(snapshot)});
  const std::uint64_t store_generation = store_failure.begin();
  store_failure.catalog_fake.write_result = PERSISTENT_STORAGE_IO_ERROR;
  CHECK(store_failure.orchestrator->post_catalog_completion(
      store_generation, CatalogTransportResult::Response, 200, body));
  CHECK(store_failure.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
  CHECK(store_failure.catalog_fake.remove_calls == 0);
}

void test_fallback_policy() {
  const CatalogSnapshot snapshot = parsed_fixture();
  for (const CatalogTransportResult result :
       {CatalogTransportResult::Unavailable, CatalogTransportResult::Timeout}) {
    Harness harness;
    CHECK(harness.catalog.store(snapshot) == CatalogStateResult::Ok);
    harness.prepare({matched_mapping(snapshot)});
    const std::uint64_t generation = harness.begin();
    CHECK(harness.orchestrator->post_catalog_completion(generation, result, 0, ""));
    CHECK(harness.orchestrator->pump().result == OrchestratorPumpResult::OfflineFallback);
    CHECK(harness.session.snapshot().state == SessionState::OfflineActive);
    CHECK(harness.orchestrator->snapshot().catalog_source == CatalogSource::Fallback);
    CHECK((harness.orchestrator->snapshot().mapping_statuses ==
           std::vector<MappingDefinitionStatus>{MappingDefinitionStatus::Matched}));
  }

  Harness missing;
  missing.prepare({matched_mapping(snapshot)});
  CHECK(missing.orchestrator->post_catalog_completion(
      missing.begin(), CatalogTransportResult::Timeout, 0, ""));
  CHECK(missing.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
  CHECK(std::string(missing.session.snapshot().block_reason) == "catalog unavailable");

  Harness corrupt;
  const std::uint8_t corrupt_cache = 0;
  CHECK(catalog_persistent_storage_fake_set_slot(&corrupt.catalog_fake, &corrupt_cache,
                                                 sizeof(corrupt_cache)));
  corrupt.prepare({matched_mapping(snapshot)});
  CHECK(corrupt.orchestrator->post_catalog_completion(
      corrupt.begin(), CatalogTransportResult::Timeout, 0, ""));
  CHECK(corrupt.orchestrator->pump().result == OrchestratorPumpResult::Blocked);

  Harness stale_digest;
  CatalogSnapshot stale = snapshot;
  for (auto& set : stale.sets)
    for (auto& item : set.achievements)
      if (item.id == 101) item.definition_digest[0] ^= 1;
  CHECK(stale_digest.catalog.store(stale) == CatalogStateResult::Ok);
  stale_digest.prepare({matched_mapping(snapshot)});
  CHECK(stale_digest.orchestrator->post_catalog_completion(
      stale_digest.begin(), CatalogTransportResult::Unavailable, 0, ""));
  CHECK(stale_digest.orchestrator->pump().result == OrchestratorPumpResult::Blocked);

  Harness changed;
  CHECK(changed.catalog.store(snapshot) == CatalogStateResult::Ok);
  MappingDefinition different = matched_mapping(snapshot);
  different.expected_digest[0] ^= 1;
  changed.prepare({different});
  CHECK(changed.orchestrator->post_catalog_completion(
      changed.begin(), CatalogTransportResult::Timeout, 0, ""));
  CHECK(changed.orchestrator->pump().result == OrchestratorPumpResult::Blocked);

  Harness unavailable_storage;
  unavailable_storage.catalog_fake.read_result = PERSISTENT_STORAGE_IO_ERROR;
  unavailable_storage.prepare({matched_mapping(snapshot)});
  CHECK(unavailable_storage.orchestrator->post_catalog_completion(
      unavailable_storage.begin(), CatalogTransportResult::Timeout, 0, ""));
  CHECK(unavailable_storage.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
}

void test_ambiguous_or_invalid_completions() {
  const CatalogSnapshot snapshot = parsed_fixture();
  const std::string body = fixture();
  for (const CatalogTransportResult result :
       {CatalogTransportResult::Response, CatalogTransportResult::Canceled}) {
    Harness harness;
    CHECK(harness.catalog.store(snapshot) == CatalogStateResult::Ok);
    harness.prepare({matched_mapping(snapshot)});
    const std::uint64_t generation = harness.begin();
    const int status = result == CatalogTransportResult::Response ? 500 : 0;
    const std::string_view completion_body =
        result == CatalogTransportResult::Response ? std::string_view(body) : std::string_view();
    CHECK(harness.orchestrator->post_catalog_completion(generation, result, status,
                                                         completion_body));
    CHECK(harness.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
    CHECK(harness.session.snapshot().state == SessionState::Blocked);
  }

  Harness parser;
  parser.prepare({matched_mapping(snapshot)});
  CHECK(parser.orchestrator->post_catalog_completion(
      parser.begin(), CatalogTransportResult::Response, 200, "{"));
  CHECK(parser.orchestrator->pump().result == OrchestratorPumpResult::Blocked);

  Harness malformed;
  malformed.prepare({matched_mapping(snapshot)});
  CHECK(malformed.orchestrator->post_catalog_completion(
      malformed.begin(), CatalogTransportResult::Timeout, 200, ""));
  CHECK(malformed.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
}

void test_begin_contract() {
  const CatalogSnapshot snapshot = parsed_fixture();
  Harness no_account;
  no_account.prepare({matched_mapping(snapshot)}, false);
  CHECK(no_account.orchestrator->begin(kGame).result ==
        OrchestratorBeginResult::NeedsAuthentication);
  CHECK(no_account.session.snapshot().state == SessionState::NeedsAuthentication);

  Harness invalid_account;
  invalid_account.prepare({matched_mapping(snapshot)}, false);
  invalid_account.account_fake.get_result = SECRET_STORAGE_IO_ERROR;
  CHECK(invalid_account.orchestrator->begin(kGame).result ==
        OrchestratorBeginResult::AccountUnavailable);

  Harness config;
  config.prepare({matched_mapping(snapshot)});
  CHECK(config.orchestrator->begin({3935, kGame.game_hash}).result ==
        OrchestratorBeginResult::InvalidConfiguration);
  CHECK(config.orchestrator->begin({3934, "0d02d0c796d09d6df9109ffba0dca876"}).result ==
        OrchestratorBeginResult::InvalidConfiguration);

  Harness empty;
  empty.prepare({});
  CHECK(empty.orchestrator->begin(kGame).result ==
        OrchestratorBeginResult::InvalidConfiguration);

  Harness too_many;
  too_many.prepare(std::vector<MappingDefinition>(4097, matched_mapping(snapshot)));
  CHECK(too_many.orchestrator->begin(kGame).result ==
        OrchestratorBeginResult::InvalidConfiguration);

  Harness wrong_thread;
  wrong_thread.prepare({matched_mapping(snapshot)});
  OrchestratorBeginResult result = OrchestratorBeginResult::RequestReady;
  std::thread thread([&] { result = wrong_thread.orchestrator->begin(kGame).result; });
  thread.join();
  CHECK(result == OrchestratorBeginResult::InvalidState);
  CHECK(wrong_thread.session.snapshot().state == SessionState::NeedsAuthentication);
  OrchestratorPumpResult pump_result = OrchestratorPumpResult::Blocked;
  std::thread pump_thread([&] { pump_result = wrong_thread.orchestrator->pump().result; });
  pump_thread.join();
  CHECK(pump_result == OrchestratorPumpResult::Idle);
}

void test_lifecycle_and_generations() {
  const CatalogSnapshot snapshot = parsed_fixture();
  Harness harness;
  harness.prepare({matched_mapping(snapshot)});
  const std::uint64_t first = harness.begin();
  CHECK(!harness.orchestrator->post_catalog_completion(first + 1,
                                                       CatalogTransportResult::Timeout, 0, ""));
  CHECK(harness.orchestrator->post_catalog_completion(first, CatalogTransportResult::Timeout, 0,
                                                      ""));
  CHECK(!harness.orchestrator->post_catalog_completion(first, CatalogTransportResult::Timeout, 0,
                                                       ""));
  CHECK(harness.orchestrator->invalidate());
  CHECK(!harness.orchestrator->post_catalog_completion(first, CatalogTransportResult::Timeout, 0,
                                                       ""));
  CHECK(harness.session.snapshot().state == SessionState::WaitingForDisc);
  CHECK(harness.orchestrator->snapshot().catalog_source == CatalogSource::None);

  CHECK(harness.session.begin_hashing_disc());
  CHECK(harness.session.require_authentication());
  const auto second = harness.orchestrator->begin(kGame);
  CHECK(second.result == OrchestratorBeginResult::RequestReady);
  CHECK(second.catalog && second.catalog->generation == first + 1);
  if (second.catalog) {
    CHECK(!harness.orchestrator->post_catalog_completion(
        first, CatalogTransportResult::Timeout, 0, ""));
    CHECK(harness.orchestrator->post_catalog_completion(
        second.catalog->generation, CatalogTransportResult::Response, 200, fixture()));
    const auto start = harness.orchestrator->pump();
    CHECK(start.result == OrchestratorPumpResult::StartSessionReady);
    CHECK(start.start_session && start.start_session->generation == first + 2);
  }

  Harness shutdown;
  shutdown.prepare({matched_mapping(snapshot)});
  const std::uint64_t generation = shutdown.begin();
  CHECK(shutdown.orchestrator->shutdown());
  CHECK(!shutdown.orchestrator->post_catalog_completion(
      generation, CatalogTransportResult::Timeout, 0, ""));
  CHECK(shutdown.session.snapshot().state == SessionState::ShuttingDown);

  Harness oversized;
  oversized.prepare({matched_mapping(snapshot)});
  const std::string body(dusk::ra::core::protocol::kMaxCatalogResponseBytes + 1, 'x');
  CHECK(oversized.orchestrator->post_catalog_completion(
      oversized.begin(), CatalogTransportResult::Response, 200, body));
  CHECK(oversized.orchestrator->pump().result == OrchestratorPumpResult::Blocked);

  Harness exhausted;
  exhausted.prepare({matched_mapping(snapshot)});
  exhausted.session.generation_ = std::numeric_limits<std::uint64_t>::max();
  const auto exhaustion = exhausted.orchestrator->begin(kGame);
  CHECK(exhaustion.catalog && exhaustion.catalog->generation ==
                                std::numeric_limits<std::uint64_t>::max());
  if (exhaustion.catalog) {
    CHECK(exhausted.orchestrator->post_catalog_completion(
        exhaustion.catalog->generation, CatalogTransportResult::Response, 200, fixture()));
    CHECK(exhausted.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
  }
  CHECK(exhausted.session.snapshot().state == SessionState::Blocked);
}

void test_concurrent_post_lifecycle() {
  const CatalogSnapshot snapshot = parsed_fixture();
  for (const bool shuts_down : {false, true}) {
    Harness harness;
    harness.prepare({matched_mapping(snapshot)});
    const std::uint64_t generation = harness.begin();
    std::atomic<bool> start{false};
    std::thread worker([&] {
      while (!start.load(std::memory_order_acquire)) {}
      for (int index = 0; index < 256; ++index)
        harness.orchestrator->post_catalog_completion(generation, CatalogTransportResult::Timeout,
                                                      0, "");
    });
    start.store(true, std::memory_order_release);
    if (shuts_down) CHECK(harness.orchestrator->shutdown());
    else CHECK(harness.orchestrator->invalidate());
    worker.join();
    CHECK(!harness.orchestrator->post_catalog_completion(
        generation, CatalogTransportResult::Timeout, 0, ""));
    CHECK(harness.orchestrator->snapshot().catalog_source == CatalogSource::None);
    CHECK(harness.session.snapshot().state ==
          (shuts_down ? SessionState::ShuttingDown : SessionState::WaitingForDisc));
  }
}

}  // namespace

int main() {
  test_fresh_paths();
  test_blocked_fresh_paths();
  test_fallback_policy();
  test_ambiguous_or_invalid_completions();
  test_begin_contract();
  test_lifecycle_and_generations();
  test_concurrent_post_lifecycle();
  return failures == 0 ? 0 : 1;
}
