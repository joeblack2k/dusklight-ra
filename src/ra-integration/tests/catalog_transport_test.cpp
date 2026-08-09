#include "account_secret_storage_fake.h"
#include "catalog_persistent_storage_fake.h"
#include "catalog_transport.hpp"
#include "protocol/catalog_protocol.hpp"
#include "start_session_transport.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace dusk::ra::core;

namespace {
alignas(std::max_align_t) unsigned char context_bytes[8];
ModContext* const context = reinterpret_cast<ModContext*>(context_bytes);

std::string fixture() {
  std::ifstream input("tests/fixtures/ra-game-sets.json", std::ios::binary);
  return {std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
}

struct FakeHttp {
  struct Request {
    HttpRequestHandle handle{};
    HttpCompletionFn callback = nullptr;
    void* data = nullptr;
    std::string url;
    std::string body;
    std::vector<std::pair<std::string, std::string>> headers;
    std::uint32_t timeout = 0;
    std::uint32_t limit = 0;
    bool canceled = false;
  };
  bool fail_begin = false;
  std::uint64_t next_handle = 1;
  unsigned begin_calls = 0;
  unsigned cancel_calls = 0;
  std::vector<Request> requests;
  Request* saved = nullptr;
  HttpCompletionFn saved_callback = nullptr;
  void* saved_data = nullptr;
  HttpRequestHandle saved_handle{};

  static FakeHttp* current;
  static ModResult begin(ModContext* owner, const HttpRequestDesc* desc,
                         HttpCompletionFn callback, void* data,
                         HttpRequestHandle* out) {
    auto& fake = *current;
    assert(owner == context && desc && callback && out);
    ++fake.begin_calls;
    if (fake.fail_begin) return MOD_ERROR;
    Request request;
    request.handle = {fake.next_handle++};
    request.callback = callback;
    request.data = data;
    request.url.assign(desc->url, desc->url_size);
    request.body.assign(reinterpret_cast<const char*>(desc->body), desc->body_size);
    request.timeout = desc->timeout_ms;
    request.limit = desc->max_response_size;
    for (std::size_t i = 0; i < desc->header_count; ++i)
      request.headers.emplace_back(
          std::string(desc->headers[i].name, desc->headers[i].name_size),
          std::string(desc->headers[i].value, desc->headers[i].value_size));
    fake.requests.push_back(std::move(request));
    fake.saved = &fake.requests.back();
    fake.saved_callback = fake.saved->callback;
    fake.saved_data = fake.saved->data;
    fake.saved_handle = fake.saved->handle;
    *out = fake.saved->handle;
    return MOD_OK;
  }
  static ModResult cancel(ModContext* owner, HttpRequestHandle handle) {
    auto& fake = *current;
    assert(owner == context);
    ++fake.cancel_calls;
    for (auto& request : fake.requests)
      if (request.handle.value == handle.value) request.canceled = true;
    return MOD_OK;
  }
  void reset() {
    fail_begin = false;
    next_handle = 1;
    begin_calls = cancel_calls = 0;
    requests.clear();
    saved = nullptr;
    saved_callback = nullptr;
    saved_data = nullptr;
    saved_handle = {};
  }
  void deliver(HttpResult result, std::uint32_t status, const std::string* body = nullptr,
               std::size_t struct_size = sizeof(HttpResponseView),
               std::uint64_t handle = 0) {
    assert(saved);
    HttpResponseView response{static_cast<std::uint32_t>(struct_size), result, status, nullptr, 0,
                              nullptr, 0};
    if (body) {
      response.body = reinterpret_cast<const std::uint8_t*>(body->data());
      response.body_size = body->size();
    }
    saved_callback(context, HttpRequestHandle{handle ? handle : saved_handle.value}, &response,
                   saved_data);
  }
  void deliver_null_response(std::uint64_t handle = 0) {
    assert(saved);
    saved_callback(context, HttpRequestHandle{handle ? handle : saved_handle.value}, nullptr,
                   saved_data);
  }
  void late() {
    if (saved_callback) saved_callback(context, saved_handle, nullptr, saved_data);
  }
};

FakeHttp* FakeHttp::current = nullptr;

struct Harness {
  AccountSecretStorageFake account_fake{};
  CatalogPersistentStorageFake catalog_fake{};
  AccountState* account = nullptr;
  CatalogState* catalog = nullptr;
  SessionCore session;
  SessionOrchestrator* orchestrator = nullptr;
  CatalogTransport* transport = nullptr;
  HttpService http{SERVICE_HEADER(HttpService, HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR),
                   FakeHttp::begin, FakeHttp::cancel};
  FakeHttp fake;
  CatalogSnapshot cached;
  MappingDefinition mapping{};

  Harness(bool cache = true) {
    FakeHttp::current = &fake;
    account_secret_storage_fake_init(&account_fake, context);
    assert(catalog_persistent_storage_fake_init(&catalog_fake, context));
    account = new AccountState(context, &account_fake.service);
    catalog = new CatalogState(context, &catalog_fake.service);
    AccountRecord record;
    std::memcpy(record.username.data(), "user", 4);
    std::memcpy(record.display_name.data(), "name", 4);
    std::memcpy(record.token.data(), "token", 5);
    record.username_size = 4;
    record.display_name_size = 4;
    record.token_size = 5;
    assert(account->store(std::move(record)) == AccountStateResult::Ok);
    assert(protocol::parse_fetch_game_sets_response(200, fixture(), cached) ==
           protocol::CatalogProtocolResult::Ok);
    for (const auto& set : cached.sets)
      for (const auto& achievement : set.achievements)
        if (achievement.id == 101) mapping.expected_digest = achievement.definition_digest;
    if (cache) assert(catalog->store(cached) == CatalogStateResult::Ok);
    assert(session.enable());
    assert(session.begin_hashing_disc());
    assert(session.require_authentication());
    orchestrator = new SessionOrchestrator(session, *account, *catalog, {{101, mapping.expected_digest}});
    transport = new CatalogTransport(*orchestrator, context, http);
  }
  ~Harness() {
    if (transport) transport->invalidate();
    if (orchestrator) orchestrator->shutdown();
    session.shutdown();
    delete transport;
    delete orchestrator;
    delete catalog;
    delete account;
    catalog_persistent_storage_fake_destroy(&catalog_fake);
    account_secret_storage_fake_destroy(&account_fake);
  }
  bool begin_catalog() {
    auto begin = orchestrator->begin({3934, "0d02d0c796d09d6df9109ffba0dca877"});
    assert(begin.catalog);
    return transport->submit(std::move(*begin.catalog));
  }
  void pump() { orchestrator->pump(); }
};

void assert_request(const FakeHttp::Request& request, std::size_t limit) {
  assert(request.url == "https://retroachievements.org/dorequest.php");
  assert(request.headers.size() == 2);
  assert(request.headers[0] ==
         std::make_pair(std::string("Content-Type"), std::string("application/x-www-form-urlencoded")));
  assert(request.headers[1] ==
         std::make_pair(std::string("User-Agent"), std::string("Dolphin/2606 (Android)")));
  assert(request.timeout == 15000);
  assert(request.limit == limit);
  assert(protocol::valid_fetch_game_sets_post_data(request.body));
}

void fresh_happy_path() {
  Harness h;
  assert(h.begin_catalog());
  assert_request(*h.fake.saved, protocol::kMaxCatalogResponseBytes);
  const auto body = fixture();
  h.fake.deliver(HTTP_RESULT_OK, 200, &body);
  assert(h.session.snapshot().state == SessionState::FetchingCatalog);
  auto outcome = h.orchestrator->pump();
  assert(outcome.start_session);
  assert(outcome.start_session->request.post_data().find("h=0") != std::string::npos);
  StartSessionTransport start(h.session, context, h.http);
  assert(start.submit(std::move(*outcome.start_session)));
  assert(h.fake.requests.size() == 2);
  assert(h.fake.requests[1].body.find("h=0") != std::string::npos);
  const std::string success = "{\"Success\":true,\"Unlocks\":[],\"HardcoreUnlocks\":[]}";
  h.fake.deliver(HTTP_RESULT_OK, 200, &success);
  assert(h.orchestrator->pump().result == OrchestratorPumpResult::SessionAdvanced);
  assert(h.session.snapshot().state == SessionState::Active);
}

void fallback_cases() {
  for (const auto result : {HTTP_RESULT_UNAVAILABLE, HTTP_RESULT_TIMEOUT}) {
    Harness h;
    assert(h.begin_catalog());
    h.fake.deliver(result, 0);
    assert(h.orchestrator->pump().result == OrchestratorPumpResult::OfflineFallback);
    assert(h.session.snapshot().state == SessionState::OfflineActive);
    assert(h.fake.requests.size() == 1);
  }
}

void fail_closed_cases() {
  struct Case { const char* name; HttpResult result; unsigned status; };
  const Case cases[] = {
      {"failed", HTTP_RESULT_FAILED, 0},
      {"response-too-large", HTTP_RESULT_RESPONSE_TOO_LARGE, 0},
      {"too-large", HTTP_RESULT_OK, 200},
      {"canceled", HTTP_RESULT_CANCELED, 0}, {"non-ok", HTTP_RESULT_OK, 500}};
  for (const auto& test : cases) {
    Harness h;
    assert(h.begin_catalog());
    if (std::string(test.name) == "too-large") {
      std::string body(protocol::kMaxCatalogResponseBytes + 1, 'x');
      h.fake.deliver(test.result, test.status, &body);
    } else {
      h.fake.deliver(test.result, test.status);
    }
    assert(h.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
    assert(h.session.snapshot().state == SessionState::Blocked);
    assert(h.fake.requests.size() == 1);
  }
  {
    Harness h;
    assert(h.begin_catalog());
    h.fake.deliver_null_response();
    assert(h.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
  }
  {
    Harness h;
    assert(h.begin_catalog());
    h.fake.deliver(HTTP_RESULT_OK, 200, nullptr, sizeof(HttpResponseView) - 1);
    assert(h.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
  }
  {
    Harness h;
    assert(h.begin_catalog());
    assert(h.fake.saved);
    HttpResponseView response{sizeof(HttpResponseView), HTTP_RESULT_OK, 200, nullptr, 0,
                              nullptr, 1};
    h.fake.saved_callback(context, h.fake.saved_handle, &response, h.fake.saved_data);
    assert(h.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
  }
}

void callback_identity_and_lifetime() {
  {
    Harness h;
    assert(h.begin_catalog());
    h.fake.deliver(HTTP_RESULT_OK, 200, nullptr, sizeof(HttpResponseView),
                   h.fake.saved_handle.value + 1);
    assert(h.session.snapshot().state == SessionState::FetchingCatalog);
    h.fake.deliver(HTTP_RESULT_UNAVAILABLE, 0);
    assert(h.orchestrator->pump().result == OrchestratorPumpResult::OfflineFallback);
    const auto before_late = h.session.snapshot();
    h.fake.late();
    assert(h.session.snapshot().state == before_late.state);
    assert(h.session.snapshot().generation == before_late.generation);
  }
  {
    Harness h;
    assert(h.begin_catalog());
    const auto callback = h.fake.saved_callback;
    const auto handle = h.fake.saved_handle;
    const auto data = h.fake.saved_data;
    h.transport->invalidate();
    assert(h.fake.cancel_calls == 1);
    callback(context, handle, nullptr, data);
    assert(h.session.snapshot().state == SessionState::FetchingCatalog);
  }
  {
    Harness h;
    assert(h.begin_catalog());
    const auto callback = h.fake.saved_callback;
    const auto handle = h.fake.saved_handle;
    const auto data = h.fake.saved_data;
    h.transport->invalidate();
    h.orchestrator->invalidate();
    callback(context, handle, nullptr, data);
    assert(h.fake.cancel_calls == 1);
  }
  {
    Harness h;
    assert(h.begin_catalog());
    const auto callback = h.fake.saved_callback;
    const auto handle = h.fake.saved_handle;
    const auto data = h.fake.saved_data;
    std::thread race([callback, handle, data] { callback(context, handle, nullptr, data); });
    h.transport->invalidate();
    race.join();
    assert(h.fake.cancel_calls <= 1);
  }
}

void start_failure() {
  Harness h;
  assert(h.begin_catalog());
  const auto body = fixture();
  h.fake.deliver(HTTP_RESULT_OK, 200, &body);
  auto outcome = h.orchestrator->pump();
  assert(outcome.start_session);
  h.fake.fail_begin = true;
  StartSessionTransport start(h.session, context, h.http);
  assert(!start.submit(std::move(*outcome.start_session)));
  assert(h.orchestrator->pump().result == OrchestratorPumpResult::Blocked);
  assert(h.session.snapshot().state == SessionState::Blocked);
}

void reusable_invalidation() {
  Harness h;
  assert(h.begin_catalog());
  const auto old_callback = h.fake.saved_callback;
  const auto old_handle = h.fake.saved_handle;
  const auto old_data = h.fake.saved_data;
  h.transport->invalidate();
  assert(h.fake.cancel_calls == 1);
  assert(h.orchestrator->invalidate());
    assert(h.session.begin_hashing_disc());
  assert(h.session.require_authentication());
  assert(h.begin_catalog());
  old_callback(context, old_handle, nullptr, old_data);
  assert(h.session.snapshot().state == SessionState::FetchingCatalog);
  h.fake.deliver(HTTP_RESULT_TIMEOUT, 0);
  assert(h.orchestrator->pump().result == OrchestratorPumpResult::OfflineFallback);
}
}  // namespace

int main() {
  fresh_happy_path();
  fallback_cases();
  fail_closed_cases();
  callback_identity_and_lifetime();
  start_failure();
  reusable_invalidation();
  return 0;
}
