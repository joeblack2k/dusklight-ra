#include "protocol/rcheevos_protocol.hpp"

#include <cstdint>
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#define private public
#include "session_core.hpp"
#undef private

#include "start_session_transport.hpp"

namespace dusk::ra::core {

struct StartSessionTransportTestAccess {
  static void exhaust_registry() noexcept {
    StartSessionTransport::exhaust_registry_for_test();
  }
};

}  // namespace dusk::ra::core

namespace {

using dusk::ra::core::SessionCore;
using dusk::ra::core::SessionState;
using dusk::ra::core::StartSessionTransport;
using dusk::ra::core::protocol::AccountView;
using dusk::ra::core::protocol::GameView;

int g_failures = 0;

void check(bool value, const char* expression, int line) {
  if (!value) {
    std::cerr << "check failed at line " << line << ": " << expression << '\n';
    ++g_failures;
  }
}

#define CHECK(value) check((value), #value, __LINE__)

constexpr AccountView kAccount{"synthetic_user", "synthetic_token"};
constexpr GameView kGame{4242, "0123456789abcdef0123456789abcdef"};
constexpr const char* kSuccessResponse =
    "{\"Success\":true,\"Unlocks\":[{\"ID\":9,\"When\":1},{\"ID\":2,\"When\":2}],"
    "\"HardcoreUnlocks\":[{\"ID\":2,\"When\":3},{\"ID\":7,\"When\":4}]}";

struct FakeHttpService {
  struct Pending {
    HttpRequestHandle handle{};
    HttpCompletionFn callback = nullptr;
    void* user_data = nullptr;
  };

  FakeHttpService() {
    instance_ = this;
    service.header = SERVICE_HEADER(HttpService, HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR);
    service.begin = begin;
    service.cancel = cancel;
  }

  ~FakeHttpService() {
    if (instance_ == this) instance_ = nullptr;
  }

  void deliver(HttpRequestHandle handle, HttpResult result, std::uint32_t status,
               const std::uint8_t* body, std::size_t body_size,
               std::uint32_t struct_size = sizeof(HttpResponseView)) {
    deliver_as(handle, handle, result, status, body, body_size, struct_size);
  }

  void deliver_as(HttpRequestHandle pending_handle, HttpRequestHandle callback_handle,
                  HttpResult result, std::uint32_t status, const std::uint8_t* body,
                  std::size_t body_size, std::uint32_t struct_size = sizeof(HttpResponseView)) {
    for (const Pending& pending : pending_) {
      if (pending.handle.value != pending_handle.value) continue;
      const HttpResponseView response{
          struct_size, result, status, nullptr, 0, body, body_size,
      };
      pending.callback(nullptr, callback_handle, &response, pending.user_data);
      return;
    }
    CHECK(false);
  }

  void deliver_text(HttpRequestHandle handle, HttpResult result, std::uint32_t status,
                    const std::string& body) {
    deliver(handle, result, status, reinterpret_cast<const std::uint8_t*>(body.data()),
            body.size());
  }

  HttpService service{};
  ModResult begin_result = MOD_OK;
  int begin_calls = 0;
  int cancel_calls = 0;
  std::uint64_t next_handle = 101;
  HttpMethod method = HTTP_METHOD_GET;
  std::string url;
  std::string body;
  std::vector<std::pair<std::string, std::string>> headers;
  std::uint32_t timeout_ms = 0;
  std::uint32_t max_response_size = 0;
  std::vector<Pending> pending_;

 private:
  static ModResult begin(ModContext*, const HttpRequestDesc* request, HttpCompletionFn callback,
                         void* user_data, HttpRequestHandle* out_handle) {
    FakeHttpService& fake = *instance_;
    ++fake.begin_calls;
    fake.method = request->method;
    fake.url.assign(request->url, request->url_size);
    fake.body.assign(reinterpret_cast<const char*>(request->body), request->body_size);
    fake.headers.clear();
    for (std::size_t index = 0; index < request->header_count; ++index) {
      const HttpHeader& header = request->headers[index];
      fake.headers.emplace_back(std::string(header.name, header.name_size),
                                std::string(header.value, header.value_size));
    }
    fake.timeout_ms = request->timeout_ms;
    fake.max_response_size = request->max_response_size;
    if (fake.begin_result != MOD_OK) return fake.begin_result;
    *out_handle = HttpRequestHandle{fake.next_handle++};
    fake.pending_.push_back(Pending{*out_handle, callback, user_data});
    return MOD_OK;
  }

  static ModResult cancel(ModContext*, HttpRequestHandle) {
    ++instance_->cancel_calls;
    return MOD_OK;
  }

  static FakeHttpService* instance_;
};

FakeHttpService* FakeHttpService::instance_ = nullptr;

void set_generation(SessionCore& core, std::uint64_t generation) {
  std::lock_guard<std::mutex> lock(core.mutex_);
  core.generation_ = generation;
}

std::size_t queued_body_bytes(SessionCore& core) {
  std::lock_guard<std::mutex> lock(core.mutex_);
  return core.completion_ ? core.completion_->body.size() : 0;
}

void enter_fetching_catalog(SessionCore& core) {
  CHECK(core.enable());
  CHECK(core.begin_hashing_disc());
  CHECK(core.require_authentication());
  CHECK(core.begin_authentication());
  CHECK(core.authentication_accepted());
}

std::optional<dusk::ra::core::StartSessionEpoch> start_session(SessionCore& core,
                                                                 StartSessionTransport& transport) {
  auto epoch = core.begin_start_session(kAccount, kGame);
  CHECK(epoch.has_value());
  if (epoch) CHECK(transport.submit(std::move(*epoch)));
  return epoch;
}

void test_transitions_and_generations() {
  SessionCore core;
  CHECK(core.snapshot().state == SessionState::Disabled);
  CHECK(core.snapshot().generation == 0);
  CHECK(!core.begin_hashing_disc());
  CHECK(!core.reject_disc());
  CHECK(!core.authentication_accepted());
  CHECK(core.enable());
  CHECK(!core.enable());
  CHECK(core.begin_hashing_disc());
  CHECK(core.reject_disc());
  CHECK(core.snapshot().state == SessionState::UnsupportedDisc);
  CHECK(core.invalidate());
  CHECK(core.snapshot().state == SessionState::WaitingForDisc);
  CHECK(core.snapshot().generation == 1);
  CHECK(core.begin_hashing_disc());
  CHECK(core.require_authentication());
  CHECK(core.begin_authentication());
  CHECK(core.authentication_rejected());
  CHECK(core.snapshot().state == SessionState::NeedsAuthentication);
  CHECK(core.begin_authentication());
  CHECK(core.authentication_accepted());
  CHECK(core.snapshot().state == SessionState::FetchingCatalog);
  CHECK(!core.catalog_available());

  const auto epoch = core.begin_start_session(kAccount, kGame);
  CHECK(epoch.has_value());
  CHECK(epoch->generation == 2);
  CHECK(epoch->request.valid());
  CHECK(core.snapshot().state == SessionState::StartingSession);
  CHECK(core.snapshot().generation == 2);
  CHECK(!core.begin_start_session(kAccount, kGame).has_value());
  core.post_start_session_completion(epoch->generation, 200, kSuccessResponse);
  CHECK(core.pump());
  const auto active = core.snapshot();
  CHECK(active.state == SessionState::Active);
  CHECK((active.remote_unlocks == std::vector<std::uint32_t>{2, 7, 9}));
  CHECK(!core.pump());
  CHECK(core.invalidate());
  CHECK(core.snapshot().generation == 3);
  CHECK(core.snapshot().remote_unlocks.empty());
  CHECK(core.shutdown());
  CHECK(core.snapshot().state == SessionState::ShuttingDown);
  CHECK(core.snapshot().generation == 4);
  CHECK(!core.shutdown());
  CHECK(core.snapshot().generation == 4);
  CHECK(!core.invalidate());

  SessionCore disabled;
  CHECK(disabled.shutdown());
  CHECK(disabled.snapshot().state == SessionState::ShuttingDown);
  CHECK(disabled.snapshot().generation == 1);
}

void test_catalog_direct_path_and_wrap() {
  SessionCore direct;
  CHECK(direct.enable());
  CHECK(direct.begin_hashing_disc());
  CHECK(direct.catalog_available());
  CHECK(direct.snapshot().state == SessionState::FetchingCatalog);

  SessionCore wrapped;
  enter_fetching_catalog(wrapped);
  set_generation(wrapped, std::numeric_limits<std::uint64_t>::max());
  CHECK(!wrapped.begin_start_session(kAccount, kGame).has_value());
  const auto snapshot = wrapped.snapshot();
  CHECK(snapshot.state == SessionState::Blocked);
  CHECK(snapshot.generation == std::numeric_limits<std::uint64_t>::max());
  CHECK(std::string(snapshot.block_reason) == "session generation exhausted");
  CHECK(!wrapped.begin_start_session(kAccount, kGame).has_value());
  const auto repeated = wrapped.snapshot();
  CHECK(repeated.state == snapshot.state);
  CHECK(repeated.generation == snapshot.generation);
  CHECK(std::string(repeated.block_reason) == snapshot.block_reason);
  CHECK(repeated.remote_unlocks.empty());
}

void test_generation_exhaustion_operations() {
  SessionCore invalidated;
  enter_fetching_catalog(invalidated);
  set_generation(invalidated, std::numeric_limits<std::uint64_t>::max() - 1);
  const auto invalidate_epoch = invalidated.begin_start_session(kAccount, kGame);
  CHECK(invalidate_epoch.has_value());
  CHECK(invalidate_epoch->generation == std::numeric_limits<std::uint64_t>::max());
  invalidated.post_start_session_completion(invalidate_epoch->generation, 200, kSuccessResponse);
  CHECK(queued_body_bytes(invalidated) != 0);
  CHECK(!invalidated.invalidate());
  const auto invalidate_first = invalidated.snapshot();
  CHECK(invalidate_first.state == SessionState::Blocked);
  CHECK(invalidate_first.generation == std::numeric_limits<std::uint64_t>::max());
  CHECK(std::string(invalidate_first.block_reason) == "session generation exhausted");
  CHECK(invalidate_first.remote_unlocks.empty());
  CHECK(queued_body_bytes(invalidated) == 0);
  CHECK(!invalidated.invalidate());
  const auto invalidate_repeated = invalidated.snapshot();
  CHECK(invalidate_repeated.state == invalidate_first.state);
  CHECK(invalidate_repeated.generation == invalidate_first.generation);
  CHECK(std::string(invalidate_repeated.block_reason) == invalidate_first.block_reason);
  CHECK(invalidate_repeated.remote_unlocks.empty());

  SessionCore shut_down;
  enter_fetching_catalog(shut_down);
  set_generation(shut_down, std::numeric_limits<std::uint64_t>::max() - 1);
  const auto shutdown_epoch = shut_down.begin_start_session(kAccount, kGame);
  CHECK(shutdown_epoch.has_value());
  CHECK(shutdown_epoch->generation == std::numeric_limits<std::uint64_t>::max());
  shut_down.post_start_session_completion(shutdown_epoch->generation, 200, kSuccessResponse);
  CHECK(shut_down.pump());
  CHECK(!shut_down.snapshot().remote_unlocks.empty());
  CHECK(!shut_down.shutdown());
  const auto shutdown_first = shut_down.snapshot();
  CHECK(shutdown_first.state == SessionState::Blocked);
  CHECK(shutdown_first.generation == std::numeric_limits<std::uint64_t>::max());
  CHECK(std::string(shutdown_first.block_reason) == "session generation exhausted");
  CHECK(shutdown_first.remote_unlocks.empty());
  CHECK(!shut_down.shutdown());
  const auto shutdown_repeated = shut_down.snapshot();
  CHECK(shutdown_repeated.state == shutdown_first.state);
  CHECK(shutdown_repeated.generation == shutdown_first.generation);
  CHECK(std::string(shutdown_repeated.block_reason) == shutdown_first.block_reason);
  CHECK(shutdown_repeated.remote_unlocks.empty());

  SessionCore protocol_blocked;
  enter_fetching_catalog(protocol_blocked);
  const auto epoch = protocol_blocked.begin_start_session(kAccount, kGame);
  CHECK(epoch.has_value());
  protocol_blocked.post_start_session_completion(epoch->generation, 200, "{");
  CHECK(protocol_blocked.pump());
  CHECK(protocol_blocked.snapshot().state == SessionState::Blocked);
  CHECK(protocol_blocked.shutdown());
  CHECK(protocol_blocked.snapshot().state == SessionState::ShuttingDown);
  CHECK(protocol_blocked.snapshot().generation == epoch->generation + 1);
}

void test_protocol_request() {
  dusk::ra::core::protocol::OwnedRequest request;
  CHECK(dusk::ra::core::protocol::build_start_session_request(kAccount, kGame, request) ==
        dusk::ra::core::protocol::ProtocolResult::Ok);
  CHECK(request.valid());
  CHECK(request.url().find("dorequest.php") != std::string_view::npos);
  CHECK(dusk::ra::core::protocol::valid_start_session_post_data(request.post_data()));
  CHECK(request.post_data().find("h=0") != std::string_view::npos);
  const char* post_data_address = request.post_data().data();
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data("r=startsession"));
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data("r=startsession&h=1"));
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data(
      "r=startsession&r=startsession&h=0"));
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data(
      "r=startsession&r=other&h=0"));
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data(
      "r=startsession&h=0&h=1"));
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data(
      "r=startsession&h=0&h=0"));
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data("r=startsession&&h=0"));
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data("r=startsession&h=0&"));
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data("r=startsession&h"));

  dusk::ra::core::protocol::OwnedRequest moved(std::move(request));
  CHECK(moved.valid());
  CHECK(moved.post_data().data() == post_data_address);
  CHECK(dusk::ra::core::protocol::valid_start_session_post_data(moved.post_data()));

  GameView empty_hash{kGame.game_id, ""};
  dusk::ra::core::protocol::OwnedRequest invalid;
  CHECK(dusk::ra::core::protocol::build_start_session_request(kAccount, empty_hash, invalid) ==
        dusk::ra::core::protocol::ProtocolResult::InvalidArgument);
  dusk::ra::core::protocol::OwnedRequest missing_user;
  CHECK(dusk::ra::core::protocol::build_start_session_request({"", kAccount.api_token}, kGame,
                                                              missing_user) ==
        dusk::ra::core::protocol::ProtocolResult::InvalidArgument);
  dusk::ra::core::protocol::OwnedRequest missing_token;
  CHECK(dusk::ra::core::protocol::build_start_session_request({kAccount.username, ""}, kGame,
                                                              missing_token) ==
        dusk::ra::core::protocol::ProtocolResult::InvalidArgument);
  dusk::ra::core::protocol::OwnedRequest missing_game_id;
  CHECK(dusk::ra::core::protocol::build_start_session_request(
            kAccount, {0, kGame.game_hash}, missing_game_id) ==
        dusk::ra::core::protocol::ProtocolResult::InvalidArgument);
}

void test_transport_happy_path_and_borrowed_response() {
  SessionCore core;
  FakeHttpService fake;
  StartSessionTransport transport(core, nullptr, fake.service);
  enter_fetching_catalog(core);
  const auto epoch = start_session(core, transport);
  CHECK(epoch.has_value());
  CHECK(fake.begin_calls == 1);
  CHECK(fake.method == HTTP_METHOD_POST);
  CHECK(fake.url.rfind("https://", 0) == 0);
  CHECK(dusk::ra::core::protocol::valid_start_session_post_data(fake.body));
  CHECK(fake.body.find("h=0") != std::string::npos);
  CHECK(fake.headers.size() == 2);
  CHECK(fake.headers[0] == std::make_pair(std::string("Content-Type"),
                                           std::string("application/x-www-form-urlencoded")));
  CHECK(fake.headers[1] ==
        std::make_pair(std::string("User-Agent"), std::string("Dusklight-RA-Core/0.1")));
  CHECK(fake.timeout_ms == StartSessionTransport::kTimeoutMs);
  CHECK(fake.timeout_ms == 15000);
  CHECK(fake.max_response_size == dusk::ra::core::protocol::kMaxStartSessionResponseBytes);

  std::string borrowed = kSuccessResponse;
  const HttpRequestHandle handle = fake.pending_.front().handle;
  fake.deliver_text(handle, HTTP_RESULT_OK, 200, borrowed);
  borrowed.clear();
  borrowed.shrink_to_fit();
  CHECK(core.snapshot().state == SessionState::StartingSession);
  CHECK(core.pump());
  const auto snapshot = core.snapshot();
  CHECK(snapshot.state == SessionState::Active);
  CHECK((snapshot.remote_unlocks == std::vector<std::uint32_t>{2, 7, 9}));
}

void test_transport_begin_rejection() {
  SessionCore core;
  FakeHttpService fake;
  fake.begin_result = MOD_UNAVAILABLE;
  StartSessionTransport transport(core, nullptr, fake.service);
  enter_fetching_catalog(core);
  auto epoch = core.begin_start_session(kAccount, kGame);
  CHECK(epoch.has_value());
  CHECK(!transport.submit(std::move(*epoch)));
  CHECK(fake.begin_calls == 1);
  CHECK(core.pump());
  CHECK(core.snapshot().state == SessionState::Blocked);
  CHECK(!core.pump());
}

void test_transport_failed_results() {
  const HttpResult results[] = {
      HTTP_RESULT_UNAVAILABLE,
      HTTP_RESULT_CANCELED,
      HTTP_RESULT_RESPONSE_TOO_LARGE,
      HTTP_RESULT_FAILED,
  };
  for (const HttpResult result : results) {
    SessionCore core;
    FakeHttpService fake;
    StartSessionTransport transport(core, nullptr, fake.service);
    enter_fetching_catalog(core);
    const auto epoch = start_session(core, transport);
    CHECK(epoch.has_value());
    fake.deliver_text(fake.pending_.front().handle, result, 0, kSuccessResponse);
    CHECK(core.pump());
    CHECK(core.snapshot().state == SessionState::Blocked);
  }

  const std::string cases[] = {kSuccessResponse, "", "{"};
  const std::uint32_t statuses[] = {500, 200, 200};
  for (std::size_t index = 0; index < std::size(cases); ++index) {
    SessionCore core;
    FakeHttpService fake;
    StartSessionTransport transport(core, nullptr, fake.service);
    enter_fetching_catalog(core);
    const auto epoch = start_session(core, transport);
    CHECK(epoch.has_value());
    fake.deliver_text(fake.pending_.front().handle, HTTP_RESULT_OK, statuses[index], cases[index]);
    CHECK(core.pump());
    CHECK(core.snapshot().state == SessionState::Blocked);
  }

  SessionCore core;
  FakeHttpService fake;
  StartSessionTransport transport(core, nullptr, fake.service);
  enter_fetching_catalog(core);
  const auto epoch = start_session(core, transport);
  CHECK(epoch.has_value());
  const std::string oversized(dusk::ra::core::protocol::kMaxStartSessionResponseBytes + 1, 'x');
  fake.deliver_text(fake.pending_.front().handle, HTTP_RESULT_OK, 200, oversized);
  CHECK(core.pump());
  CHECK(core.snapshot().state == SessionState::Blocked);

  SessionCore malformed_view;
  FakeHttpService malformed_fake;
  StartSessionTransport malformed_transport(malformed_view, nullptr, malformed_fake.service);
  enter_fetching_catalog(malformed_view);
  const auto malformed_epoch = start_session(malformed_view, malformed_transport);
  CHECK(malformed_epoch.has_value());
  malformed_fake.deliver(malformed_fake.pending_.front().handle, HTTP_RESULT_OK, 200, nullptr, 0,
                         0);
  CHECK(malformed_view.pump());
  CHECK(malformed_view.snapshot().state == SessionState::Blocked);
}

void test_transport_invalidation_and_late_callbacks() {
  SessionCore core;
  FakeHttpService fake;
  StartSessionTransport transport(core, nullptr, fake.service);
  enter_fetching_catalog(core);
  const auto first = start_session(core, transport);
  CHECK(first.has_value());
  const HttpRequestHandle first_handle = fake.pending_.front().handle;
  transport.invalidate();
  transport.invalidate();
  CHECK(fake.cancel_calls == 1);
  CHECK(core.invalidate());
  CHECK(core.begin_hashing_disc());
  CHECK(core.catalog_available());
  const auto second = start_session(core, transport);
  CHECK(second.has_value());
  const HttpRequestHandle second_handle = fake.pending_.back().handle;
  fake.deliver_text(first_handle, HTTP_RESULT_OK, 200, kSuccessResponse);
  CHECK(!core.pump());
  CHECK(core.snapshot().state == SessionState::StartingSession);
  fake.deliver_as(second_handle, HttpRequestHandle{second_handle.value + 99}, HTTP_RESULT_OK, 200,
                  reinterpret_cast<const std::uint8_t*>(kSuccessResponse),
                  std::char_traits<char>::length(kSuccessResponse));
  CHECK(!core.pump());
  fake.deliver_text(second_handle, HTTP_RESULT_OK, 200, kSuccessResponse);
  CHECK(core.pump());
  CHECK(core.snapshot().state == SessionState::Active);
  fake.deliver_text(second_handle, HTTP_RESULT_OK, 200, kSuccessResponse);
  CHECK(!core.pump());

  SessionCore shutting_down;
  FakeHttpService shutdown_fake;
  StartSessionTransport shutdown_transport(shutting_down, nullptr, shutdown_fake.service);
  enter_fetching_catalog(shutting_down);
  const auto shutdown_epoch = start_session(shutting_down, shutdown_transport);
  CHECK(shutdown_epoch.has_value());
  const HttpRequestHandle shutdown_handle = shutdown_fake.pending_.front().handle;
  shutdown_transport.shutdown();
  shutdown_transport.shutdown();
  CHECK(shutdown_fake.cancel_calls == 1);
  CHECK(shutting_down.shutdown());
  shutdown_fake.deliver_text(shutdown_handle, HTTP_RESULT_CANCELED, 0, "");
  CHECK(!shutting_down.pump());
  CHECK(shutting_down.snapshot().state == SessionState::ShuttingDown);
}

void test_transport_destroyed_callback_is_noop() {
  FakeHttpService fake;
  void* previous_token = nullptr;
  for (int index = 0; index < 3; ++index) {
    SessionCore core;
    enter_fetching_catalog(core);
    HttpRequestHandle handle{};
    {
      auto transport = std::make_unique<StartSessionTransport>(core, nullptr, fake.service);
      const auto epoch = start_session(core, *transport);
      CHECK(epoch.has_value());
      const FakeHttpService::Pending& pending = fake.pending_.back();
      handle = pending.handle;
      CHECK(pending.user_data != previous_token);
      previous_token = pending.user_data;
      transport->shutdown();
    }
    fake.deliver_text(handle, HTTP_RESULT_CANCELED, 0, "");
    CHECK(!core.pump());
    CHECK(core.snapshot().state == SessionState::StartingSession);
  }
  CHECK(fake.cancel_calls == 3);
}

void test_transport_concurrent_destruction() {
  constexpr int kIterations = 32;
  for (int index = 0; index < kIterations; ++index) {
    SessionCore core;
    FakeHttpService fake;
    enter_fetching_catalog(core);
    auto transport = std::make_unique<StartSessionTransport>(core, nullptr, fake.service);
    const auto epoch = start_session(core, *transport);
    CHECK(epoch.has_value());
    const HttpRequestHandle handle = fake.pending_.front().handle;
    std::atomic<bool> started = false;
    std::thread worker([&] {
      started.store(true, std::memory_order_release);
      fake.deliver_text(handle, HTTP_RESULT_OK, 200, kSuccessResponse);
    });
    while (!started.load(std::memory_order_acquire))
      std::this_thread::yield();
    transport.reset();
    worker.join();
    CHECK(core.snapshot().state == SessionState::StartingSession);
  }
}

void test_transport_worker_completion() {
  SessionCore core;
  FakeHttpService fake;
  StartSessionTransport transport(core, nullptr, fake.service);
  enter_fetching_catalog(core);
  const auto epoch = start_session(core, transport);
  CHECK(epoch.has_value());
  const HttpRequestHandle handle = fake.pending_.front().handle;
  std::thread worker([&] { fake.deliver_text(handle, HTTP_RESULT_OK, 200, kSuccessResponse); });
  worker.join();
  CHECK(core.snapshot().state == SessionState::StartingSession);
  CHECK(core.pump());
  CHECK(core.snapshot().state == SessionState::Active);
}

void test_transport_validation_rejects_without_begin() {
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data("r=startsession"));
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data(
      "r=startsession&r=startsession&h=0"));
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data("r=startsession&h=1"));
  CHECK(!dusk::ra::core::protocol::valid_start_session_post_data("r=startsession&&h=0"));

  SessionCore core;
  FakeHttpService fake;
  StartSessionTransport transport(core, nullptr, fake.service);
  CHECK(!transport.submit({1, {}}));
  CHECK(fake.begin_calls == 0);
}

void test_transport_registry_exhaustion() {
  SessionCore core;
  FakeHttpService fake;
  StartSessionTransport transport(core, nullptr, fake.service);
  enter_fetching_catalog(core);
  auto epoch = core.begin_start_session(kAccount, kGame);
  CHECK(epoch.has_value());
  dusk::ra::core::StartSessionTransportTestAccess::exhaust_registry();
  CHECK(!transport.submit(std::move(*epoch)));
  CHECK(fake.begin_calls == 0);
  CHECK(core.pump());
  CHECK(core.snapshot().state == SessionState::Blocked);
  CHECK(!core.pump());
}

void test_worker_and_completion_rejection() {
  SessionCore core;
  core.post_start_session_completion(1, 200, kSuccessResponse);
  CHECK(!core.pump());
  enter_fetching_catalog(core);
  const auto before_invalid_start = core.snapshot();
  CHECK(!core.begin_start_session(kAccount, {0, kGame.game_hash}).has_value());
  CHECK(core.snapshot().state == before_invalid_start.state);
  CHECK(core.snapshot().generation == before_invalid_start.generation);
  const auto epoch = core.begin_start_session(kAccount, kGame);
  CHECK(epoch.has_value());

  std::thread worker([&] {
    core.post_start_session_completion(epoch->generation, 200, kSuccessResponse);
  });
  worker.join();
  CHECK(core.snapshot().state == SessionState::StartingSession);
  CHECK(core.snapshot().remote_unlocks.empty());
  std::thread wrong_thread([&] {
    CHECK(!core.pump());
    CHECK(!core.invalidate());
    CHECK(!core.begin_hashing_disc());
  });
  wrong_thread.join();
  CHECK(core.snapshot().state == SessionState::StartingSession);
  CHECK(core.pump());
  CHECK(core.snapshot().state == SessionState::Active);

  SessionCore duplicate;
  enter_fetching_catalog(duplicate);
  const auto duplicate_epoch = duplicate.begin_start_session(kAccount, kGame);
  CHECK(duplicate_epoch.has_value());
  duplicate.post_start_session_completion(duplicate_epoch->generation, 200, kSuccessResponse);
  duplicate.post_start_session_completion(duplicate_epoch->generation, 500, "");
  CHECK(duplicate.pump());
  CHECK(duplicate.snapshot().state == SessionState::Active);

  SessionCore stale;
  enter_fetching_catalog(stale);
  const auto stale_epoch = stale.begin_start_session(kAccount, kGame);
  CHECK(stale_epoch.has_value());
  stale.post_start_session_completion(stale_epoch->generation, 200, kSuccessResponse);
  CHECK(stale.invalidate());
  CHECK(stale.snapshot().remote_unlocks.empty());
  CHECK(!stale.pump());
  CHECK(stale.begin_hashing_disc());
  CHECK(stale.catalog_available());
  const auto next_epoch = stale.begin_start_session(kAccount, kGame);
  CHECK(next_epoch.has_value());
  stale.post_start_session_completion(stale_epoch->generation, 200, kSuccessResponse);
  CHECK(!stale.pump());
  stale.post_start_session_completion(next_epoch->generation, 200, kSuccessResponse);
  CHECK(stale.pump());
  CHECK(stale.snapshot().state == SessionState::Active);
}

void test_rejected_responses_and_shutdown() {
  const std::string oversized(dusk::ra::core::protocol::kMaxStartSessionResponseBytes + 1, 'x');
  const std::string failures[] = {"{", "{\"Success\":false}", "", kSuccessResponse, oversized};
  const int statuses[] = {200, 200, 200, 500, 200};

  for (std::size_t index = 0; index < std::size(failures); ++index) {
    SessionCore core;
    enter_fetching_catalog(core);
    const auto epoch = core.begin_start_session(kAccount, kGame);
    CHECK(epoch.has_value());
    core.post_start_session_completion(epoch->generation, statuses[index], failures[index]);
    if (index == std::size(failures) - 1)
      CHECK(queued_body_bytes(core) == 0);
    CHECK(core.pump());
    CHECK(core.snapshot().state == SessionState::Blocked);
    CHECK(core.snapshot().remote_unlocks.empty());
  }

  SessionCore core;
  enter_fetching_catalog(core);
  const auto epoch = core.begin_start_session(kAccount, kGame);
  CHECK(epoch.has_value());
  core.post_start_session_completion(epoch->generation, 200, kSuccessResponse);
  CHECK(core.invalidate());
  CHECK(core.snapshot().remote_unlocks.empty());
  CHECK(core.shutdown());
  core.post_start_session_completion(epoch->generation, 200, kSuccessResponse);
  CHECK(!core.pump());
  CHECK(core.snapshot().state == SessionState::ShuttingDown);
  CHECK(core.snapshot().remote_unlocks.empty());
}

}  // namespace

int main() {
  std::cout << "running transitions and generations\n";
  test_transitions_and_generations();
  std::cout << "running direct catalog and wrap prevention\n";
  test_catalog_direct_path_and_wrap();
  std::cout << "running generation exhaustion operations\n";
  test_generation_exhaustion_operations();
  std::cout << "running request serialization\n";
  test_protocol_request();
  std::cout << "running transport happy path and borrowed response\n";
  test_transport_happy_path_and_borrowed_response();
  std::cout << "running transport begin rejection\n";
  test_transport_begin_rejection();
  std::cout << "running transport failed results\n";
  test_transport_failed_results();
  std::cout << "running transport invalidation and late callbacks\n";
  test_transport_invalidation_and_late_callbacks();
  std::cout << "running transport destruction callback safety\n";
  test_transport_destroyed_callback_is_noop();
  std::cout << "running transport concurrent destruction safety\n";
  test_transport_concurrent_destruction();
  std::cout << "running transport worker completion\n";
  test_transport_worker_completion();
  std::cout << "running transport validation\n";
  test_transport_validation_rejects_without_begin();
  std::cout << "running transport registry exhaustion\n";
  test_transport_registry_exhaustion();
  std::cout << "running worker completion ownership\n";
  test_worker_and_completion_rejection();
  std::cout << "running rejected response and shutdown handling\n";
  test_rejected_responses_and_shutdown();
  if (g_failures != 0) {
    std::cerr << "ra-core session kernel tests failed: " << g_failures << '\n';
    return EXIT_FAILURE;
  }
  std::cout << "ra-core session kernel tests: passed\n";
  return EXIT_SUCCESS;
}
