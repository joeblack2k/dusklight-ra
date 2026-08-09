#include "award_scheduler.hpp"
#include "catalog_persistent_storage_fake.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace dusk::ra::core;
using namespace dusk::ra::core::protocol;

namespace {
alignas(std::max_align_t) std::array<unsigned char, 8> context_bytes{};
ModContext* const context =
    reinterpret_cast<ModContext*>(context_bytes.data());

struct Checks {
  int count = 0;
  int failures = 0;
  void check(bool value, const char* expression, int line) {
    ++count;
    if (!value) {
      ++failures;
      std::fprintf(stderr, "CHECK failed at line %d: %s\n", line, expression);
    }
  }
};
#define CHECK(h, x) (h).check((x), #x, __LINE__)

struct FakeHttp {
  struct Request {
    HttpCompletionFn callback = nullptr;
    void* data = nullptr;
    HttpRequestHandle handle{};
    HttpMethod method{};
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    std::uint32_t timeout = 0;
    std::uint32_t cap = 0;
  };

  static FakeHttp* active;
  std::vector<Request> requests;
  ModResult begin_result = MOD_OK;
  bool zero_handle = false;
  std::uint64_t next_handle = 1;
  int begin_calls = 0;
  int cancel_calls = 0;

  static ModResult begin(ModContext* ctx, const HttpRequestDesc* desc,
                         HttpCompletionFn callback, void* data,
                         HttpRequestHandle* out_handle) {
    FakeHttp& fake = *active;
    ++fake.begin_calls;
    if (ctx != context || !desc || !callback || !out_handle ||
        fake.begin_result != MOD_OK)
      return fake.begin_result == MOD_OK ? MOD_ERROR : fake.begin_result;
    Request request;
    request.callback = callback;
    request.data = data;
    request.handle = {fake.zero_handle ? 0 : fake.next_handle++};
    request.method = desc->method;
    request.url.assign(desc->url, desc->url_size);
    request.body.assign(reinterpret_cast<const char*>(desc->body),
                        desc->body_size);
    request.timeout = desc->timeout_ms;
    request.cap = desc->max_response_size;
    for (std::size_t index = 0; index < desc->header_count; ++index) {
      request.headers.emplace_back(
          std::string(desc->headers[index].name,
                      desc->headers[index].name_size),
          std::string(desc->headers[index].value,
                      desc->headers[index].value_size));
    }
    fake.requests.push_back(std::move(request));
    *out_handle = fake.requests.back().handle;
    return MOD_OK;
  }

  static ModResult cancel(ModContext*, HttpRequestHandle) {
    if (active) ++active->cancel_calls;
    return MOD_OK;
  }

  void deliver(HttpResult result, std::uint32_t status = 200,
               const std::string& body = {}, std::uint64_t handle = 0) {
    Request& request = requests.back();
    HttpResponseView response{sizeof(HttpResponseView), result, status,
                              nullptr, 0, nullptr, 0};
    if (!body.empty()) {
      response.body =
          reinterpret_cast<const std::uint8_t*>(body.data());
      response.body_size = body.size();
    }
    request.callback(context,
                     {handle ? handle : request.handle.value},
                     &response, request.data);
  }
};
FakeHttp* FakeHttp::active = nullptr;

IntentStoreIdentity identity() {
  IntentStoreIdentity value;
  value.account_digest.fill(7);
  value.game_id = kAwardGameId;
  std::copy(kAwardGameHash.begin(), kAwardGameHash.end(),
            value.game_hash.begin());
  return value;
}

DurableIntent intent(std::uint32_t id, std::uint64_t fact_time = 1000) {
  DurableIntent value;
  value.achievement_id = id;
  value.fact_fingerprint.fill(static_cast<std::uint8_t>(id));
  value.fact_fingerprint[0] = static_cast<std::uint8_t>(id);
  value.fact_fingerprint[1] = static_cast<std::uint8_t>(id >> 8);
  value.fact_time_unix_ms = fact_time;
  value.sequence = 100 + id;
  value.mapping_revision = "1";
  value.evidence = {static_cast<std::uint8_t>(id), 1};
  return value;
}

struct Harness {
  Checks& checks;
  CatalogPersistentStorageFake storage{};
  IntentStoreIdentity store_identity = identity();
  IntentStore store;
  HttpService http{};
  FakeHttp fake;
  std::unique_ptr<AwardScheduler> scheduler;

  explicit Harness(Checks& h, std::uint64_t generation = 7,
                   ModContext* scheduler_context = context)
      : checks(h), store(context, &storage.service, store_identity) {
    CHECK(checks,
          catalog_persistent_storage_fake_init(&storage, context));
    const std::string path = IntentStore::path_for(store_identity);
    CHECK(checks, catalog_persistent_storage_fake_set_expected_path(
                      &storage, path.c_str()));
    CHECK(checks, store.load() == IntentStoreResult::NotFound);
    http.header = (ServiceHeader)SERVICE_HEADER(
        HttpService, HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR);
    http.begin = FakeHttp::begin;
    http.cancel = FakeHttp::cancel;
    FakeHttp::active = &fake;
    scheduler = std::make_unique<AwardScheduler>(
        scheduler_context, http, store, generation);
  }

  ~Harness() {
    scheduler.reset();
    store.shutdown();
    catalog_persistent_storage_fake_destroy(&storage);
    if (FakeHttp::active == &fake) FakeHttp::active = nullptr;
  }

  void add(std::uint32_t id, std::uint64_t fact_time = 1000) {
    CHECK(checks,
          store.append_durable(intent(id, fact_time)) ==
              IntentStoreResult::Ok);
  }

  DurableIntentState state(std::uint32_t id) {
    IntentStoreView view{};
    CHECK(checks, store.view(&view) == IntentStoreResult::Ok);
    const auto found = std::find_if(
        view.intents->begin(), view.intents->end(),
        [id](const DurableIntent& value) {
          return value.achievement_id == id;
        });
    CHECK(checks, found != view.intents->end());
    return found == view.intents->end()
               ? DurableIntentState::BlockedDefinitionChanged
               : found->state;
  }
};

constexpr AccountView kAccount{"user", "token"};
const std::string kAwarded =
    R"({"Success":1,"Score":12,"SoftcoreScore":8,"AchievementID":1,"AchievementsRemaining":4})";
const std::string kAlready =
    R"({"Success":false,"Error":"User already has this achievement awarded."})";

void test_request_and_selection(Checks& h) {
  Harness harness(h);
  CHECK(h, harness.scheduler->pump() == AwardSchedulerResult::NoWork);

  AwardSchedulerResult wrong_schedule = AwardSchedulerResult::Submitted;
  AwardSchedulerResult wrong_pump = AwardSchedulerResult::Submitted;
  std::thread wrong_thread([&] {
    wrong_schedule = harness.scheduler->schedule_next(kAccount, 2000);
    wrong_pump = harness.scheduler->pump();
    harness.scheduler->invalidate();
  });
  wrong_thread.join();
  CHECK(h, wrong_schedule == AwardSchedulerResult::InvalidState);
  CHECK(h, wrong_pump == AwardSchedulerResult::InvalidState);

  harness.add(1);
  harness.add(2);
  harness.add(3);
  CHECK(h, harness.store.confirm_durable(1, 101) ==
               IntentStoreResult::Ok);
  CHECK(h, harness.store.reconcile({}, {{3, "1"}}) ==
               IntentStoreResult::Ok);
  CHECK(h, harness.state(1) == DurableIntentState::Confirmed);
  CHECK(h, harness.state(2) ==
               DurableIntentState::BlockedDefinitionChanged);
  CHECK(h, harness.state(3) == DurableIntentState::Queued);

  CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
               AwardSchedulerResult::Submitted);
  CHECK(h, harness.fake.requests.size() == 1);
  const auto& request = harness.fake.requests.back();
  CHECK(h, request.method == HTTP_METHOD_POST);
  CHECK(h, request.url ==
               "https://retroachievements.org/dorequest.php");
  CHECK(h, request.headers.size() == 2);
  if (request.headers.size() == 2) {
    CHECK(h, (request.headers[0] ==
              std::pair<std::string, std::string>{
                  "Content-Type",
                  "application/x-www-form-urlencoded"}));
    CHECK(h, (request.headers[1] ==
              std::pair<std::string, std::string>{
                  "User-Agent", "Dolphin/2606 (Android)"}));
  }
  CHECK(h, request.timeout == 15000);
  CHECK(h, request.cap == 65536);
  CHECK(h, valid_award_post_data(request.body, 3, 1));
  CHECK(h, request.body.find("&h=0") != std::string::npos);
  CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
               AwardSchedulerResult::Deferred);
  CHECK(h, harness.scheduler->pump() == AwardSchedulerResult::Deferred);

  const std::string awarded_three =
      R"({"Success":1,"Score":12,"SoftcoreScore":8,"AchievementID":3,"AchievementsRemaining":4})";
  std::thread callback(
      [&] { harness.fake.deliver(HTTP_RESULT_OK, 200, awarded_three); });
  callback.join();
  CHECK(h, harness.state(3) == DurableIntentState::Queued);
  CHECK(h, harness.scheduler->pump() ==
               AwardSchedulerResult::Confirmed);
  CHECK(h, harness.state(3) == DurableIntentState::Confirmed);
  CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
               AwardSchedulerResult::NoWork);
}

void test_unlock_ages(Checks& h) {
  const struct {
    std::uint64_t fact;
    std::uint64_t now;
    std::uint32_t seconds;
  } cases[] = {
      {1000, 1000, 0},
      {1000, 2999, 1},
      {1, 1 + (static_cast<std::uint64_t>(
                    std::numeric_limits<std::uint32_t>::max()) +
                10) *
                   1000,
       std::numeric_limits<std::uint32_t>::max()},
  };
  for (const auto& value : cases) {
    Harness harness(h);
    harness.add(1, value.fact);
    CHECK(h, harness.scheduler->schedule_next(kAccount, value.now) ==
                 AwardSchedulerResult::Submitted);
    CHECK(h, valid_award_post_data(harness.fake.requests.back().body, 1,
                                  value.seconds));
  }

  Harness future(h);
  future.add(1, 2000);
  CHECK(h, future.scheduler->schedule_next(kAccount, 1000) ==
               AwardSchedulerResult::Deferred);
  CHECK(h, future.fake.requests.empty());
  CHECK(h, future.scheduler->schedule_next(kAccount, 3000) ==
               AwardSchedulerResult::Submitted);
  CHECK(h, valid_award_post_data(
               future.fake.requests.back().body, 1, 1));

  Harness mixed(h);
  mixed.add(1, 5000);
  mixed.add(2, 1000);
  CHECK(h, mixed.scheduler->schedule_next(kAccount, 2000) ==
               AwardSchedulerResult::Submitted);
  CHECK(h, valid_award_post_data(
               mixed.fake.requests.back().body, 2, 1));
  mixed.fake.deliver(HTTP_RESULT_TIMEOUT);
  CHECK(h, mixed.scheduler->pump() == AwardSchedulerResult::Deferred);
  CHECK(h, mixed.scheduler->schedule_next(kAccount, 6000) ==
               AwardSchedulerResult::Submitted);
  CHECK(h, valid_award_post_data(
               mixed.fake.requests.back().body, 1, 1));
}

void test_invalid_inputs_and_submit_refusal(Checks& h) {
  {
    Harness harness(h);
    harness.add(1);
    CHECK(h, harness.scheduler->schedule_next({"", "token"}, 2000) ==
                 AwardSchedulerResult::InvalidState);
    CHECK(h, harness.scheduler->schedule_next({"user", ""}, 2000) ==
                 AwardSchedulerResult::InvalidState);
    const std::string long_user(257, 'u');
    CHECK(h, harness.scheduler->schedule_next({long_user, "token"}, 2000) ==
                 AwardSchedulerResult::InvalidState);
    CHECK(h, harness.fake.begin_calls == 0);
  }
  {
    Harness harness(h);
    harness.add(1);
    const std::string long_token(513, 't');
    CHECK(h, harness.scheduler->schedule_next({"user", long_token}, 2000) ==
                 AwardSchedulerResult::InvalidState);
    CHECK(h, harness.fake.begin_calls == 0);
  }
  {
    Harness harness(h);
    harness.add(1);
    const std::string nul_user("u\0ser", 5);
    CHECK(h, harness.scheduler->schedule_next({nul_user, "token"}, 2000) ==
                 AwardSchedulerResult::InvalidState);
    CHECK(h, harness.fake.begin_calls == 0);
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::NoWork);
  }
  {
    Harness harness(h);
    harness.add(1);
    harness.http.begin = nullptr;
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::Deferred);
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::NoWork);
  }
  {
    Harness harness(h);
    harness.add(1);
    harness.fake.begin_result = MOD_ERROR;
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::Deferred);
    CHECK(h, harness.fake.begin_calls == 1);
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::NoWork);
  }
  {
    Harness harness(h);
    harness.add(1);
    harness.fake.zero_handle = true;
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::Deferred);
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::NoWork);
  }
  {
    Harness zero_generation(h, 0);
    zero_generation.add(1);
    CHECK(h, zero_generation.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::InvalidState);
  }
  {
    Harness null_context(h, 7, nullptr);
    null_context.add(1);
    CHECK(h, null_context.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::InvalidState);
  }
}

void test_confirmed_responses(Checks& h) {
  for (const std::string* body : {&kAwarded, &kAlready}) {
    Harness harness(h);
    harness.add(1);
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::Submitted);
    harness.fake.deliver(HTTP_RESULT_OK, 200, *body);
    CHECK(h, harness.scheduler->pump() ==
                 AwardSchedulerResult::Confirmed);
    CHECK(h, harness.state(1) == DurableIntentState::Confirmed);
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::NoWork);

    IntentStore reload(context, &harness.storage.service,
                       harness.store_identity);
    IntentStoreView view{};
    CHECK(h, reload.load() == IntentStoreResult::Ok);
    CHECK(h, reload.view(&view) == IntentStoreResult::Ok &&
                 view.intents->front().state ==
                     DurableIntentState::Confirmed);
    reload.shutdown();
  }
}

void run_deferred_case(Checks& h, HttpResult transport_result,
                       std::uint32_t status, const std::string& body,
                       AwardSchedulerResult expected,
                       bool blocks_generation = false) {
  Harness harness(h);
  harness.add(1);
  harness.add(2);
  CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
               AwardSchedulerResult::Submitted);
  harness.fake.deliver(transport_result, status, body);
  CHECK(h, harness.scheduler->pump() == expected);
  CHECK(h, harness.state(1) == DurableIntentState::Queued);
  const auto request_count = harness.fake.requests.size();
  const auto next = harness.scheduler->schedule_next(kAccount, 2000);
  if (blocks_generation) {
    CHECK(h, next == AwardSchedulerResult::InvalidState);
    CHECK(h, harness.fake.requests.size() == request_count);
  } else {
    CHECK(h, next == AwardSchedulerResult::Submitted);
    CHECK(h, harness.fake.requests.size() == request_count + 1);
    CHECK(h, valid_award_post_data(
                 harness.fake.requests.back().body, 2, 1));
  }
}

void test_deferred_responses(Checks& h) {
  for (const HttpResult result :
       {HTTP_RESULT_UNAVAILABLE, HTTP_RESULT_TIMEOUT, HTTP_RESULT_FAILED,
        HTTP_RESULT_RESPONSE_TOO_LARGE, HTTP_RESULT_CANCELED}) {
    run_deferred_case(h, result, 0, {},
                      AwardSchedulerResult::Deferred);
  }
  run_deferred_case(h, HTTP_RESULT_OK, 503, "x",
                    AwardSchedulerResult::Deferred);
  run_deferred_case(h, HTTP_RESULT_OK, 200, "{}",
                    AwardSchedulerResult::Deferred);
  run_deferred_case(
      h, HTTP_RESULT_OK, 200,
      R"({"Success":false,"Error":"Authentication failed"})",
      AwardSchedulerResult::PermanentFailure, true);
}

void test_fail_closed_completions(Checks& h) {
  {
    Harness harness(h);
    harness.add(1);
    const std::vector<std::uint8_t> stable(
        harness.storage.slot,
        harness.storage.slot + harness.storage.slot_size);
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::Submitted);
    harness.storage.write_result = PERSISTENT_STORAGE_IO_ERROR;
    harness.fake.deliver(HTTP_RESULT_OK, 200, kAwarded);
    CHECK(h, harness.scheduler->pump() == AwardSchedulerResult::Blocked);
    CHECK(h, harness.state(1) == DurableIntentState::Queued);
    CHECK(h, stable == std::vector<std::uint8_t>(
                           harness.storage.slot,
                           harness.storage.slot +
                               harness.storage.slot_size));
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::InvalidState);
  }
  {
    Harness harness(h);
    harness.add(1);
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::Submitted);
    AwardTransportCompletion wrong{
        99, 1, AwardTransportOutcome::Response,
        {AwardResult::Awarded, 0, 0, 0}};
    harness.scheduler->post_award_completion(wrong);
    CHECK(h, harness.scheduler->pump() == AwardSchedulerResult::Blocked);
    CHECK(h, harness.state(1) == DurableIntentState::Queued);
  }
  {
    Harness harness(h);
    harness.add(1);
    harness.scheduler->post_award_completion(
        {7, 1, AwardTransportOutcome::Response,
         {AwardResult::Awarded, 0, 0, 0}});
    CHECK(h, harness.scheduler->pump() == AwardSchedulerResult::Blocked);
    CHECK(h, harness.state(1) == DurableIntentState::Queued);
  }
  {
    Harness harness(h);
    harness.add(1);
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::Submitted);
    const AwardTransportCompletion completion{
        7, 1, AwardTransportOutcome::Response,
        {AwardResult::Awarded, 0, 0, 0}};
    harness.scheduler->post_award_completion(completion);
    harness.scheduler->post_award_completion(
        {7, 2, AwardTransportOutcome::Response,
         {AwardResult::Awarded, 0, 0, 0}});
    CHECK(h, harness.scheduler->pump() ==
                 AwardSchedulerResult::Confirmed);
    CHECK(h, harness.state(1) == DurableIntentState::Confirmed);
    CHECK(h, harness.scheduler->pump() == AwardSchedulerResult::NoWork);
  }
}

void test_late_callbacks(Checks& h) {
  {
    Harness harness(h);
    harness.add(1);
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::Submitted);
    harness.scheduler->invalidate();
    harness.fake.deliver(HTTP_RESULT_OK, 200, kAwarded);
    CHECK(h, harness.state(1) == DurableIntentState::Queued);
    CHECK(h, harness.scheduler->pump() ==
                 AwardSchedulerResult::InvalidState);
  }
  {
    Harness harness(h);
    harness.add(1);
    CHECK(h, harness.scheduler->schedule_next(kAccount, 2000) ==
                 AwardSchedulerResult::Submitted);
    harness.scheduler.reset();
    harness.fake.deliver(HTTP_RESULT_OK, 200, kAwarded);
    CHECK(h, harness.state(1) == DurableIntentState::Queued);
  }
}
}  // namespace

int main() {
  Checks checks;
  test_request_and_selection(checks);
  test_unlock_ages(checks);
  test_invalid_inputs_and_submit_refusal(checks);
  test_confirmed_responses(checks);
  test_deferred_responses(checks);
  test_fail_closed_completions(checks);
  test_late_callbacks(checks);
  std::printf("award scheduler checks: %d\n", checks.count);
  return checks.failures != 0;
}
