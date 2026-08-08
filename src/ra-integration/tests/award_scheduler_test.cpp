#include "award_scheduler.hpp"
#include "catalog_persistent_storage_fake.h"

#include <array>
#include <cstdio>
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
  static ModResult begin(ModContext* ctx, const HttpRequestDesc* desc,
                         HttpCompletionFn callback, void* data,
                         HttpRequestHandle* handle) {
    if (active == nullptr || ctx != context || desc == nullptr || handle == nullptr)
      return MOD_ERROR;
    active->callback = callback;
    active->data = data;
    active->body.assign(reinterpret_cast<const char*>(desc->body), desc->body_size);
    *handle = {1};
    return MOD_OK;
  }
  static ModResult cancel(ModContext*, HttpRequestHandle) { return MOD_OK; }
};
FakeHttp* FakeHttp::active = nullptr;

int failures = 0;
void check(bool value, const char* expression, int line) {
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
  CHECK(scheduler.schedule_next({"user", "token"}, 2000) ==
        AwardSchedulerResult::Deferred);
  scheduler.invalidate();
  CHECK(scheduler.schedule_next({"user", "token"}, 2000) ==
        AwardSchedulerResult::InvalidState);
  catalog_persistent_storage_fake_destroy(&storage);
  std::printf("award scheduler checks: 7\n");
  return failures;
}
