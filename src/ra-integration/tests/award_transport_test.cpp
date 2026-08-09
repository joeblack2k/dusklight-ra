#include "award_transport.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace dusk::ra::core;
using namespace dusk::ra::core::protocol;

namespace {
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

alignas(std::max_align_t) unsigned char context_bytes[8];
ModContext* context = reinterpret_cast<ModContext*>(context_bytes);

struct FakeHttp {
  struct Request {
    HttpRequestHandle handle{};
    HttpCompletionFn callback{};
    void* data{};
    HttpMethod method{};
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    std::uint32_t timeout = 0;
    std::uint32_t cap = 0;
  };
  static FakeHttp* active;
  std::vector<Request> requests;
  bool fail_begin = false;
  std::uint64_t next_handle = 1;

  static ModResult begin(ModContext* c, const HttpRequestDesc* d, HttpCompletionFn cb,
                          void* data, HttpRequestHandle* out) {
    FakeHttp& f = *active;
    if (c != context || f.fail_begin) return MOD_ERROR;
    Request r;
    r.handle = {f.next_handle++};
    r.callback = cb;
    r.data = data;
    r.method = d->method;
    r.url.assign(d->url, d->url_size);
    r.body.assign(reinterpret_cast<const char*>(d->body), d->body_size);
    r.timeout = d->timeout_ms;
    r.cap = d->max_response_size;
    for (std::size_t i = 0; i < d->header_count; ++i)
      r.headers.emplace_back(std::string(d->headers[i].name, d->headers[i].name_size),
                             std::string(d->headers[i].value, d->headers[i].value_size));
    f.requests.push_back(std::move(r));
    *out = f.requests.back().handle;
    return MOD_OK;
  }
  static ModResult cancel(ModContext*, HttpRequestHandle) { return MOD_OK; }

  void deliver(HttpResult result, std::uint32_t status = 200,
               const std::string* body = nullptr, std::uint32_t struct_size = sizeof(HttpResponseView),
               std::uint64_t handle = 0) {
    Request& request = requests.back();
    HttpResponseView response{struct_size, result, status, nullptr, 0, nullptr, 0};
    if (body) {
      response.body = reinterpret_cast<const std::uint8_t*>(body->data());
      response.body_size = body->size();
    }
    request.callback(context, {handle ? handle : request.handle.value}, &response, request.data);
  }
  void deliver_null_response(std::uint64_t handle = 0) {
    Request& request = requests.back();
    request.callback(context, {handle ? handle : request.handle.value}, nullptr, request.data);
  }
  void deliver_custom(HttpResult result, const std::uint8_t* body, std::size_t body_size,
                      std::uint64_t handle = 0) {
    Request& request = requests.back();
    HttpResponseView response{sizeof(HttpResponseView), result, 200, nullptr, 0, body, body_size};
    request.callback(context, {handle ? handle : request.handle.value}, &response, request.data);
  }
};
FakeHttp* FakeHttp::active = nullptr;

struct Sink final : AwardTransportSink {
  std::vector<AwardTransportCompletion> completions;
  void post_award_completion(AwardTransportCompletion completion) noexcept override {
    completions.push_back(completion);
  }
};

struct BlockingSink final : AwardTransportSink {
  std::mutex mutex;
  std::condition_variable condition;
  bool entered = false;
  bool released = false;

  void post_award_completion(AwardTransportCompletion) noexcept override {
    std::unique_lock lock(mutex);
    entered = true;
    condition.notify_all();
    condition.wait(lock, [this] { return released; });
  }
};

AwardTransportEpoch epoch(std::uint64_t generation = 7) {
  AwardTransportEpoch e{generation, 101, 12, {}};
  build_award_request({{"user", "token"}, {kAwardGameId, kAwardGameHash},
                       e.achievement_id, e.seconds_since_unlock}, e.request);
  return e;
}

void expect_last(Checks& h, const Sink& sink, AwardTransportOutcome outcome,
                 AwardResult result = AwardResult::InvalidResponse) {
  CHECK(h, !sink.completions.empty());
  if (!sink.completions.empty()) {
    CHECK(h, sink.completions.back().outcome == outcome);
    if (outcome == AwardTransportOutcome::Response)
      CHECK(h, sink.completions.back().response.result == result);
  }
}

void response_matrix(Checks& h, AwardTransport& transport, FakeHttp& fake, Sink& sink) {
  const std::string awarded =
      R"({"Success":1,"Score":12,"SoftcoreScore":8,"AchievementID":101,"AchievementsRemaining":4})";
  const std::string already =
      R"({"Success":false,"Error":"User already has this achievement awarded."})";
  const std::string permanent = R"({"Success":false,"Error":"Authentication failed"})";
  const std::string invalid = "{}";
  const std::string transient = "x";
  const std::pair<const std::string*, AwardResult> valid[] = {
      {&awarded, AwardResult::Awarded}, {&already, AwardResult::AlreadyAwarded},
      {&permanent, AwardResult::PermanentFailure}, {&invalid, AwardResult::InvalidResponse},
      {&transient, AwardResult::Transient}};
  for (const auto& item : valid) {
    CHECK(h, transport.submit(epoch()));
    fake.deliver(HTTP_RESULT_OK, item.second == AwardResult::Transient ? 503 : 200, item.first);
    expect_last(h, sink, AwardTransportOutcome::Response, item.second);
  }
  CHECK(h, transport.submit(epoch())); fake.deliver(HTTP_RESULT_UNAVAILABLE); expect_last(h, sink, AwardTransportOutcome::NotSent);
  for (HttpResult result : {HTTP_RESULT_TIMEOUT, HTTP_RESULT_FAILED, HTTP_RESULT_RESPONSE_TOO_LARGE, HTTP_RESULT_CANCELED}) {
    CHECK(h, transport.submit(epoch())); fake.deliver(result); expect_last(h, sink, AwardTransportOutcome::Ambiguous);
  }
}
}  // namespace

int main() {
  Checks h;
  FakeHttp fake; FakeHttp::active = &fake;
  HttpService service{SERVICE_HEADER(HttpService, HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR),
                      FakeHttp::begin, FakeHttp::cancel};
  HttpService missing_service{SERVICE_HEADER(HttpService, HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR),
                              nullptr, FakeHttp::cancel};
  Sink sink;
  AwardTransport transport(sink, context, service);

  CHECK(h, !transport.submit(AwardTransportEpoch{}));
  auto invalid = epoch(); invalid.generation = 0; CHECK(h, !transport.submit(std::move(invalid)));
  invalid = epoch(); invalid.request = {}; CHECK(h, !transport.submit(std::move(invalid)));
  AwardTransport missing_transport(sink, context, missing_service);
  CHECK(h, !missing_transport.submit(epoch()));
  fake.fail_begin = true; CHECK(h, !transport.submit(epoch())); fake.fail_begin = false;
  fake.next_handle = 0; CHECK(h, !transport.submit(epoch())); fake.next_handle = 1;

  auto submitted_epoch = epoch();
  const std::string expected_body(submitted_epoch.request.post_data());
  CHECK(h, transport.submit(std::move(submitted_epoch)));
  CHECK(h, fake.requests.back().method == HTTP_METHOD_POST);
  CHECK(h, fake.requests.back().url == "https://retroachievements.org/dorequest.php");
  CHECK(h, fake.requests.back().body == expected_body);
  CHECK(h, fake.requests.back().headers.size() == 2);
  if (fake.requests.back().headers.size() == 2) {
    CHECK(h, (fake.requests.back().headers[0] ==
              std::pair<std::string, std::string>{"Content-Type", "application/x-www-form-urlencoded"}));
    CHECK(h, (fake.requests.back().headers[1] ==
              std::pair<std::string, std::string>{"User-Agent", "Dolphin/2606 (Android)"}));
  }
  CHECK(h, fake.requests.back().timeout == 15000 && fake.requests.back().cap == 65536);
  CHECK(h, !transport.submit(epoch()));
  const std::string awarded =
      R"({"Success":1,"Score":12,"SoftcoreScore":8,"AchievementID":101,"AchievementsRemaining":4})";
  fake.deliver(HTTP_RESULT_OK, 200, &awarded);
  expect_last(h, sink, AwardTransportOutcome::Response, AwardResult::Awarded);

  CHECK(h, transport.submit(epoch())); const auto handle = fake.requests.back().handle.value;
  fake.deliver(HTTP_RESULT_OK, 200, nullptr, sizeof(HttpResponseView), handle + 1);
  CHECK(h, sink.completions.size() == 1);
  fake.deliver(HTTP_RESULT_OK, 200, nullptr, sizeof(HttpResponseView), handle);
  expect_last(h, sink, AwardTransportOutcome::Response, AwardResult::InvalidResponse);

  response_matrix(h, transport, fake, sink);
  for (std::uint32_t size : {0U, 1U, static_cast<std::uint32_t>(sizeof(HttpResponseView) - 1)}) {
    CHECK(h, transport.submit(epoch())); fake.deliver(HTTP_RESULT_OK, 200, nullptr, size);
    expect_last(h, sink, AwardTransportOutcome::Ambiguous);
  }
  CHECK(h, transport.submit(epoch())); fake.deliver_null_response(); expect_last(h, sink, AwardTransportOutcome::Ambiguous);
  CHECK(h, transport.submit(epoch())); fake.deliver_custom(HTTP_RESULT_OK, nullptr, 1);
  expect_last(h, sink, AwardTransportOutcome::Ambiguous);
  const std::uint8_t zero = 0;
  CHECK(h, transport.submit(epoch())); fake.deliver_custom(HTTP_RESULT_OK, &zero, 0);
  expect_last(h, sink, AwardTransportOutcome::Ambiguous);
  CHECK(h, transport.submit(epoch()));
  fake.deliver_custom(static_cast<HttpResult>(99), nullptr, 0);
  expect_last(h, sink, AwardTransportOutcome::Ambiguous);
  const std::string large(65537, 'x');
  CHECK(h, transport.submit(epoch())); fake.deliver(HTTP_RESULT_OK, 200, &large); expect_last(h, sink, AwardTransportOutcome::Ambiguous);
  const std::string exact(65536, 'x');
  CHECK(h, transport.submit(epoch())); fake.deliver(HTTP_RESULT_OK, 200, &exact); expect_last(h, sink, AwardTransportOutcome::Response);

  CHECK(h, transport.submit(epoch())); const auto before_invalidate = sink.completions.size();
  transport.invalidate(); fake.deliver(HTTP_RESULT_OK); CHECK(h, sink.completions.size() == before_invalidate);
  {
    AwardTransport doomed(sink, context, service);
    CHECK(h, doomed.submit(epoch()));
  }
  fake.deliver(HTTP_RESULT_TIMEOUT);
  CHECK(h, sink.completions.size() == before_invalidate);

  BlockingSink blocking_sink;
  auto racing = std::make_unique<AwardTransport>(blocking_sink, context, service);
  CHECK(h, racing->submit(epoch()));
  std::thread delivery([&fake] { fake.deliver(HTTP_RESULT_TIMEOUT); });
  {
    std::unique_lock lock(blocking_sink.mutex);
    blocking_sink.condition.wait(lock, [&blocking_sink] { return blocking_sink.entered; });
  }
  std::atomic<bool> destroy_finished = false;
  std::thread destroyer(
      [transport = std::move(racing), &destroy_finished]() mutable {
        transport.reset();
        destroy_finished.store(true);
      });
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  CHECK(h, !destroy_finished.load());
  {
    std::lock_guard lock(blocking_sink.mutex);
    blocking_sink.released = true;
  }
  blocking_sink.condition.notify_all();
  delivery.join();
  destroyer.join();
  CHECK(h, destroy_finished.load());

  CHECK(h, h.count > 0 && h.failures == 0);
  std::printf("award transport checks: %d\n", h.count);
  return h.failures != 0;
}
