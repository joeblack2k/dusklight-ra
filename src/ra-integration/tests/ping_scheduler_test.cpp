#include "ping_scheduler.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace dusk::ra::core;
using namespace dusk::ra::core::protocol;

namespace {

#define CHECK(...)                                                           \
  do {                                                                       \
    if (!(__VA_ARGS__)) {                                                    \
      std::fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__,       \
                   #__VA_ARGS__);                                            \
      std::abort();                                                          \
    }                                                                        \
  } while (false)

alignas(std::max_align_t) unsigned char context_bytes[8];
ModContext* context = reinterpret_cast<ModContext*>(context_bytes);
constexpr AccountView account{"user", "token"};

struct FakeHttp {
  struct Request {
    HttpRequestHandle handle{};
    HttpCompletionFn callback = nullptr;
    void* data = nullptr;
  };

  static FakeHttp* active;
  std::vector<Request> requests;
  std::vector<std::uint64_t> canceled;
  std::uint64_t next_handle = 1;
  bool fail_begin = false;

  static ModResult begin(ModContext* supplied_context,
                         const HttpRequestDesc*, HttpCompletionFn callback,
                         void* data, HttpRequestHandle* output) {
    FakeHttp& fake = *active;
    if (supplied_context != context || fake.fail_begin) return MOD_ERROR;
    fake.requests.push_back(
        {{fake.next_handle++}, callback, data});
    *output = fake.requests.back().handle;
    return MOD_OK;
  }

  static ModResult cancel(ModContext* supplied_context,
                          HttpRequestHandle handle) {
    if (supplied_context != context) return MOD_ERROR;
    active->canceled.push_back(handle.value);
    return MOD_OK;
  }

  void deliver(HttpResult result, std::uint32_t status = 200,
               const std::string& body = R"({"Success":true})") {
    Request& request = requests.back();
    HttpResponseView response{
        sizeof(HttpResponseView), result, status, nullptr, 0,
        reinterpret_cast<const std::uint8_t*>(body.data()), body.size()};
    request.callback(context, request.handle, &response, request.data);
  }
};

FakeHttp* FakeHttp::active = nullptr;

struct Harness {
  FakeHttp http;
  HttpService service{
      SERVICE_HEADER(HttpService, HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR),
      FakeHttp::begin, FakeHttp::cancel};

  Harness() { FakeHttp::active = &http; }
};

void timing_and_frames() {
  Harness harness;
  PingScheduler scheduler(context, harness.service, 7);

  CHECK(scheduler.pump(PingSessionState::Inactive, 0, 0, account) ==
         PingSchedulerResult::NoWork);
  CHECK(scheduler.pump(PingSessionState::Paused, 500, 5, account) ==
         PingSchedulerResult::NoWork);
  CHECK(scheduler.pump(PingSessionState::Active, 1000, 10, account) ==
         PingSchedulerResult::Waiting);
  CHECK(scheduler.pump(PingSessionState::Active, 30999, 11, account) ==
         PingSchedulerResult::Waiting);
  CHECK(harness.http.requests.empty());
  CHECK(scheduler.pump(PingSessionState::Active, 31000, 10, account) ==
         PingSchedulerResult::Blocked);
}

void initial_and_recurring_ping() {
  Harness harness;
  PingScheduler scheduler(context, harness.service, 7);

  CHECK(scheduler.pump(PingSessionState::Active, 1000, 10, account) ==
         PingSchedulerResult::Waiting);
  CHECK(scheduler.pump(PingSessionState::Active, 31000, 10, account) ==
         PingSchedulerResult::Waiting);
  CHECK(harness.http.requests.empty());
  CHECK(scheduler.pump(PingSessionState::Active, 31000, 11, account) ==
         PingSchedulerResult::Submitted);
  CHECK(harness.http.requests.size() == 1);
  CHECK(scheduler.pump(PingSessionState::Active, 31001, 12, account) ==
         PingSchedulerResult::Waiting);
  CHECK(harness.http.requests.size() == 1);

  harness.http.deliver(HTTP_RESULT_OK);
  CHECK(scheduler.pump(PingSessionState::Active, 31002, 12, account) ==
         PingSchedulerResult::Waiting);
  CHECK(scheduler.pump(PingSessionState::Active, 150999, 13, account) ==
         PingSchedulerResult::Waiting);
  CHECK(harness.http.requests.size() == 1);
  CHECK(scheduler.pump(PingSessionState::Active, 151000, 13, account) ==
         PingSchedulerResult::Submitted);
  CHECK(harness.http.requests.size() == 2);
}

void transient_is_rate_limited() {
  Harness harness;
  PingScheduler scheduler(context, harness.service, 8);
  scheduler.pump(PingSessionState::Active, 0, 0, account);
  CHECK(scheduler.pump(PingSessionState::Active, 30000, 1, account) ==
         PingSchedulerResult::Submitted);

  harness.http.deliver(HTTP_RESULT_OK, 503, "{}");
  CHECK(scheduler.pump(PingSessionState::Active, 30001, 2, account) ==
         PingSchedulerResult::Waiting);
  CHECK(scheduler.pump(PingSessionState::Active, 149999, 3, account) ==
         PingSchedulerResult::Waiting);
  CHECK(harness.http.requests.size() == 1);
  CHECK(scheduler.pump(PingSessionState::Active, 150000, 3, account) ==
         PingSchedulerResult::Submitted);
  CHECK(harness.http.requests.size() == 2);
}

void unavailable_and_ambiguous_are_rate_limited() {
  for (const HttpResult result :
       {HTTP_RESULT_UNAVAILABLE, HTTP_RESULT_TIMEOUT}) {
    Harness harness;
    PingScheduler scheduler(context, harness.service, 9);
    scheduler.pump(PingSessionState::Active, 0, 0, account);
    CHECK(scheduler.pump(PingSessionState::Active, 30000, 1, account) ==
           PingSchedulerResult::Submitted);
    harness.http.deliver(result);
    CHECK(scheduler.pump(PingSessionState::Active, 30001, 2, account) ==
           PingSchedulerResult::Waiting);
    CHECK(scheduler.pump(PingSessionState::Active, 149999, 3, account) ==
           PingSchedulerResult::Waiting);
    CHECK(harness.http.requests.size() == 1);
    CHECK(scheduler.pump(PingSessionState::Active, 150000, 3, account) ==
           PingSchedulerResult::Submitted);
    CHECK(harness.http.requests.size() == 2);
  }
}

void permanent_results_block() {
  const struct {
    int status;
    const char* body;
  } cases[] = {
      {401, "{}"},
      {200, R"({"Success":false,"Error":"Authentication failed"})"},
      {200, "not-json"},
  };

  for (const auto& test : cases) {
    Harness harness;
    PingScheduler scheduler(context, harness.service, 10);
    scheduler.pump(PingSessionState::Active, 0, 0, account);
    CHECK(scheduler.pump(PingSessionState::Active, 30000, 1, account) ==
           PingSchedulerResult::Submitted);
    harness.http.deliver(HTTP_RESULT_OK, test.status, test.body);
    CHECK(scheduler.pump(PingSessionState::Active, 30001, 2, account) ==
           PingSchedulerResult::Blocked);
    CHECK(scheduler.pump(PingSessionState::Active, 500000, 3, account) ==
           PingSchedulerResult::Blocked);
    CHECK(harness.http.requests.size() == 1);
  }
}

void pause_resume_coalesces() {
  Harness harness;
  PingScheduler scheduler(context, harness.service, 11);
  scheduler.pump(PingSessionState::Active, 0, 5, account);
  CHECK(scheduler.pump(PingSessionState::Active, 30000, 6, account) ==
         PingSchedulerResult::Submitted);
  CHECK(scheduler.pump(PingSessionState::Paused, 31000, 7, account) ==
         PingSchedulerResult::Waiting);
  CHECK(harness.http.canceled.size() == 1);

  const auto request_count = harness.http.requests.size();
  harness.http.deliver(HTTP_RESULT_OK);
  CHECK(scheduler.pump(PingSessionState::Active, 100000, 7, account) ==
         PingSchedulerResult::Waiting);
  CHECK(harness.http.requests.size() == request_count);
  CHECK(scheduler.pump(PingSessionState::Active, 500000, 7, account) ==
         PingSchedulerResult::Waiting);
  CHECK(harness.http.requests.size() == request_count);
  CHECK(scheduler.pump(PingSessionState::Active, 500000, 8, account) ==
         PingSchedulerResult::Submitted);
  CHECK(harness.http.requests.size() == request_count + 1);
  CHECK(scheduler.pump(PingSessionState::Active, 500001, 9, account) ==
         PingSchedulerResult::Waiting);
  CHECK(harness.http.requests.size() == request_count + 1);
}

void invalidation_and_thread_guards() {
  {
    Harness harness;
    PingScheduler scheduler(context, harness.service, 12);
    scheduler.post_ping_completion(
        {99, PingTransportOutcome::Response,
         {PingResult::Accepted}});
    CHECK(scheduler.pump(PingSessionState::Active, 0, 0, account) ==
           PingSchedulerResult::Blocked);
  }

  {
    Harness harness;
    PingScheduler scheduler(context, harness.service, 13);
    scheduler.pump(PingSessionState::Active, 0, 10, account);
    CHECK(scheduler.pump(PingSessionState::Active, 1, 9, account) ==
           PingSchedulerResult::Blocked);
  }

  {
    Harness harness;
    PingScheduler scheduler(context, harness.service, 14);
    PingSchedulerResult result = PingSchedulerResult::NoWork;
    std::thread other([&] {
      result =
          scheduler.pump(PingSessionState::Active, 0, 0, account);
    });
    other.join();
    CHECK(result == PingSchedulerResult::InvalidState);

    scheduler.invalidate();
    scheduler.post_ping_completion(
        {14, PingTransportOutcome::Response,
         {PingResult::Accepted}});
    CHECK(scheduler.pump(PingSessionState::Active, 0, 1, account) ==
           PingSchedulerResult::InvalidState);
    scheduler.invalidate();
  }

  Harness harness;
  HttpService no_begin{
      SERVICE_HEADER(HttpService, HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR),
      nullptr, FakeHttp::cancel};
  PingScheduler null_context(nullptr, harness.service, 1);
  PingScheduler zero_generation(context, harness.service, 0);
  PingScheduler missing_transport(context, no_begin, 1);
  CHECK(null_context.pump(PingSessionState::Active, 0, 0, account) ==
         PingSchedulerResult::InvalidState);
  CHECK(zero_generation.pump(PingSessionState::Active, 0, 0, account) ==
         PingSchedulerResult::InvalidState);
  CHECK(missing_transport.pump(PingSessionState::Active, 0, 0, account) ==
         PingSchedulerResult::InvalidState);
}

void off_thread_destruction_suppresses_late_callback() {
  Harness harness;
  auto scheduler =
      std::make_unique<PingScheduler>(context, harness.service, 16);
  scheduler->pump(PingSessionState::Active, 0, 0, account);
  CHECK(scheduler->pump(PingSessionState::Active, 30000, 1, account) ==
        PingSchedulerResult::Submitted);

  std::thread destroyer(
      [owned = std::move(scheduler)]() mutable { owned.reset(); });
  destroyer.join();
  CHECK(harness.http.canceled.size() == 1);
  harness.http.deliver(HTTP_RESULT_OK);
}

void callback_and_destruction_do_not_deadlock() {
  Harness harness;
  for (int iteration = 0; iteration != 128; ++iteration) {
    auto scheduler =
        std::make_unique<PingScheduler>(context, harness.service, 17);
    scheduler->pump(PingSessionState::Active, 0, 0, account);
    CHECK(scheduler->pump(PingSessionState::Active, 30000, 1, account) ==
          PingSchedulerResult::Submitted);

    std::atomic<bool> start = false;
    std::thread delivery([&] {
      while (!start.load(std::memory_order_acquire))
        std::this_thread::yield();
      harness.http.deliver(HTTP_RESULT_OK);
    });
    std::thread destroyer(
        [owned = std::move(scheduler), &start]() mutable {
          while (!start.load(std::memory_order_acquire))
            std::this_thread::yield();
          owned.reset();
        });
    start.store(true, std::memory_order_release);
    delivery.join();
    destroyer.join();
  }
}

void invalid_account_blocks_when_due() {
  Harness harness;
  PingScheduler scheduler(context, harness.service, 15);
  scheduler.pump(PingSessionState::Active, 0, 0, account);
  CHECK(scheduler.pump(PingSessionState::Active, 30000, 1, {"", ""}) ==
         PingSchedulerResult::Blocked);
  CHECK(harness.http.requests.empty());
}

}  // namespace

int main() {
  timing_and_frames();
  initial_and_recurring_ping();
  transient_is_rate_limited();
  unavailable_and_ambiguous_are_rate_limited();
  permanent_results_block();
  pause_resume_coalesces();
  invalidation_and_thread_guards();
  off_thread_destruction_suppresses_late_callback();
  callback_and_destruction_do_not_deadlock();
  invalid_account_blocks_when_due();
  return 0;
}
