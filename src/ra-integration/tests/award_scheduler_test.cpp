#include "award_scheduler.hpp"
#include "catalog_persistent_storage_fake.h"

#include <array>
#include <cstdio>
#include <cstdint>
#include <string>

using namespace dusk::ra::core;

namespace {
alignas(std::max_align_t) std::array<unsigned char, 8> context_bytes{};
ModContext* const context = reinterpret_cast<ModContext*>(context_bytes.data());

struct FakeHttp {
  static FakeHttp* active;
  HttpCompletionFn callback = nullptr;
  void* data = nullptr;
  std::string body;
  HttpRequestHandle handle{1};
  std::uint32_t requests = 0;
  std::string response_body;
  std::uint32_t response_status = 200;
  HttpResult response_result = HTTP_RESULT_OK;
  static ModResult begin(ModContext* ctx, const HttpRequestDesc* desc,
                         HttpCompletionFn callback, void* data,
                         HttpRequestHandle* handle) {
    if (active == nullptr || ctx != context || desc == nullptr || handle == nullptr)
      return MOD_ERROR;
    active->callback = callback;
    active->data = data;
    active->body.assign(reinterpret_cast<const char*>(desc->body), desc->body_size);
    active->handle = {1};
    ++active->requests;
    *handle = active->handle;
    return MOD_OK;
  }
  static ModResult cancel(ModContext*, HttpRequestHandle) { return MOD_OK; }
  void deliver() {
    HttpResponseView response{sizeof(HttpResponseView), response_result, response_status,
                              nullptr, 0,
                              reinterpret_cast<const std::uint8_t*>(response_body.data()),
                              response_body.size()};
    callback(context, handle, &response, data);
  }
};
FakeHttp* FakeHttp::active = nullptr;

int failures = 0;
int checks = 0;
void check(bool value, const char* expression, int line) {
  ++checks;
  if (!value) {
    std::fprintf(stderr, "CHECK failed at line %d: %s\n", line, expression);
    ++failures;
  }
}
#define CHECK(x) check((x), #x, __LINE__)
}

int main() {
  CatalogPersistentStorageFake storage{};
  CHECK(catalog_persistent_storage_fake_init(&storage, context));
  IntentStoreIdentity identity{};
  identity.account_digest.fill(7);
  identity.game_id = 3934;
  identity.game_hash = {{'0','1','2','3','4','5','6','7','8','9','a','b','c','d','e','f',
                         '0','1','2','3','4','5','6','7','8','9','a','b','c','d','e','f'}};
  CHECK(catalog_persistent_storage_fake_set_expected_path(
      &storage, IntentStore::path_for(identity).c_str()));
  IntentStore store(context, &storage.service, identity);
  CHECK(store.load() == IntentStoreResult::NotFound);
  DurableIntent intent{};
  intent.achievement_id = 1;
  intent.fact_fingerprint.fill(1);
  intent.fact_time_unix_ms = 1000;
  intent.sequence = 11;
  intent.mapping_revision = "1";
  intent.evidence = {1};
  CHECK(store.append_durable(intent) == IntentStoreResult::Ok);
  DurableIntent second = intent;
  second.achievement_id = 2;
  second.fact_fingerprint.fill(2);
  second.sequence = 12;
  CHECK(store.append_durable(second) == IntentStoreResult::Ok);

  HttpService http{};
  http.header = (ServiceHeader)SERVICE_HEADER(HttpService, HTTP_SERVICE_MAJOR,
                                               HTTP_SERVICE_MINOR);
  http.begin = FakeHttp::begin;
  http.cancel = FakeHttp::cancel;
  FakeHttp fake{};
  FakeHttp::active = &fake;
  AwardScheduler scheduler(context, http, store, 1);
  CHECK(scheduler.schedule_next({"user", "token"}, 2000) ==
        AwardSchedulerResult::Submitted);
  CHECK(fake.body.find("&h=0") != std::string::npos);
  fake.response_body = R"({"Success":false,"Error":"Authentication failed"})";
  fake.deliver();
  CHECK(scheduler.pump() == AwardSchedulerResult::PermanentFailure);
  IntentStoreView view{};
  CHECK(store.view(&view) == IntentStoreResult::Ok &&
        (*view.intents)[0].state == DurableIntentState::Queued);
  const auto requests_after_permanent = fake.requests;
  CHECK(scheduler.schedule_next({"user", "token"}, 2000) ==
        AwardSchedulerResult::InvalidState);
  CHECK(fake.requests == requests_after_permanent);
  CHECK(scheduler.schedule_next({"user", "token"}, 2000) ==
        AwardSchedulerResult::InvalidState);
  scheduler.invalidate();
  CHECK(scheduler.schedule_next({"user", "token"}, 2000) ==
        AwardSchedulerResult::InvalidState);
  catalog_persistent_storage_fake_destroy(&storage);
  std::printf("award scheduler checks: %d\n", checks);
  return failures;
}
