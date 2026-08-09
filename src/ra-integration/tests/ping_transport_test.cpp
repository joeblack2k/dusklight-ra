#include "ping_transport.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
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

struct FakeHttp {
  struct Request {
    HttpRequestHandle handle{};
    HttpCompletionFn callback = nullptr;
    void* data = nullptr;
    HttpMethod method{};
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    std::uint32_t timeout = 0;
    std::uint32_t response_cap = 0;
  };

  static FakeHttp* active;
  std::vector<Request> requests;
  std::vector<std::uint64_t> canceled;
  bool fail_begin = false;
  std::uint64_t next_handle = 1;

  static ModResult begin(ModContext* supplied_context,
                         const HttpRequestDesc* desc,
                         HttpCompletionFn callback, void* data,
                         HttpRequestHandle* output) {
    FakeHttp& fake = *active;
    if (supplied_context != context || fake.fail_begin) return MOD_ERROR;
    Request request;
    request.handle = {fake.next_handle++};
    request.callback = callback;
    request.data = data;
    request.method = desc->method;
    request.url.assign(desc->url, desc->url_size);
    request.body.assign(reinterpret_cast<const char*>(desc->body),
                        desc->body_size);
    request.timeout = desc->timeout_ms;
    request.response_cap = desc->max_response_size;
    for (std::size_t i = 0; i < desc->header_count; ++i) {
      request.headers.emplace_back(
          std::string(desc->headers[i].name, desc->headers[i].name_size),
          std::string(desc->headers[i].value, desc->headers[i].value_size));
    }
    fake.requests.push_back(std::move(request));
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
               const std::string* body = nullptr,
               std::uint32_t struct_size = sizeof(HttpResponseView),
               std::uint64_t handle = 0) {
    Request& request = requests.back();
    HttpResponseView response{
        struct_size, result, status, nullptr, 0, nullptr, 0};
    if (body) {
      response.body =
          reinterpret_cast<const std::uint8_t*>(body->data());
      response.body_size = body->size();
    }
    request.callback(context, {handle ? handle : request.handle.value},
                     &response, request.data);
  }

  void deliver_null(std::uint64_t handle = 0) {
    Request& request = requests.back();
    request.callback(context, {handle ? handle : request.handle.value},
                     nullptr, request.data);
  }

  void deliver_custom(HttpResult result, const std::uint8_t* body,
                      std::size_t body_size) {
    Request& request = requests.back();
    HttpResponseView response{sizeof(HttpResponseView), result, 200,
                              nullptr, 0, body, body_size};
    request.callback(context, request.handle, &response, request.data);
  }
};

FakeHttp* FakeHttp::active = nullptr;

struct Sink final : PingTransportSink {
  std::vector<PingTransportCompletion> completions;

  void post_ping_completion(PingTransportCompletion completion) noexcept override {
    completions.push_back(completion);
  }
};

struct BlockingSink final : PingTransportSink {
  std::mutex mutex;
  std::condition_variable condition;
  bool entered = false;
  bool released = false;

  void post_ping_completion(PingTransportCompletion) noexcept override {
    std::unique_lock lock(mutex);
    entered = true;
    condition.notify_all();
    condition.wait(lock, [this] { return released; });
  }
};

PingTransportEpoch epoch(std::uint64_t generation = 7) {
  PingTransportEpoch value{generation, {}};
  CHECK(build_ping_request(
             {{"user", "token"},
              {kPingGameId, kPingGameHash},
              {},
              false},
             value.request) == ProtocolResult::Ok);
  return value;
}

void expect(const Sink& sink, PingTransportOutcome outcome,
            PingResult result = PingResult::InvalidResponse) {
  CHECK(!sink.completions.empty());
  CHECK(sink.completions.back().outcome == outcome);
  if (outcome == PingTransportOutcome::Response)
    CHECK(sink.completions.back().response.result == result);
}

void response_matrix(PingTransport& transport, FakeHttp& fake, Sink& sink) {
  const std::string accepted = R"({"Success":true})";
  const std::string rejected =
      R"({"Success":false,"Error":"Authentication failed"})";
  const std::string malformed = "not-json";

  CHECK(transport.submit(epoch()));
  fake.deliver(HTTP_RESULT_OK, 200, &accepted);
  expect(sink, PingTransportOutcome::Response, PingResult::Accepted);

  CHECK(transport.submit(epoch()));
  fake.deliver(HTTP_RESULT_OK, 200, &rejected);
  expect(sink, PingTransportOutcome::Response, PingResult::Rejected);

  CHECK(transport.submit(epoch()));
  fake.deliver(HTTP_RESULT_OK, 200, &malformed);
  expect(sink, PingTransportOutcome::Response, PingResult::InvalidResponse);

  for (const int status : {408, 425, 429, 500, 599}) {
    CHECK(transport.submit(epoch()));
    fake.deliver(HTTP_RESULT_OK, status, &malformed);
    expect(sink, PingTransportOutcome::Response, PingResult::Transient);
  }
  for (const int status : {400, 401, 404}) {
    CHECK(transport.submit(epoch()));
    fake.deliver(HTTP_RESULT_OK, status, &malformed);
    expect(sink, PingTransportOutcome::Response,
           PingResult::PermanentFailure);
  }

  CHECK(transport.submit(epoch()));
  fake.deliver(HTTP_RESULT_UNAVAILABLE);
  expect(sink, PingTransportOutcome::NotSent);

  for (const HttpResult result :
       {HTTP_RESULT_TIMEOUT, HTTP_RESULT_FAILED,
        HTTP_RESULT_RESPONSE_TOO_LARGE, HTTP_RESULT_CANCELED}) {
    CHECK(transport.submit(epoch()));
    fake.deliver(result);
    expect(sink, PingTransportOutcome::Ambiguous);
  }
}

}  // namespace

int main() {
  FakeHttp fake;
  FakeHttp::active = &fake;
  HttpService service{
      SERVICE_HEADER(HttpService, HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR),
      FakeHttp::begin, FakeHttp::cancel};
  HttpService missing_begin{
      SERVICE_HEADER(HttpService, HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR),
      nullptr, FakeHttp::cancel};
  Sink sink;
  PingTransport transport(sink, context, service);

  CHECK(transport.ready());
  CHECK(!transport.submit(PingTransportEpoch{}));
  auto invalid = epoch();
  invalid.generation = 0;
  CHECK(!transport.submit(std::move(invalid)));
  invalid = epoch();
  invalid.request = {};
  CHECK(!transport.submit(std::move(invalid)));

  PingTransport unavailable(sink, context, missing_begin);
  CHECK(!unavailable.ready());
  CHECK(!unavailable.submit(epoch()));

  fake.fail_begin = true;
  CHECK(!transport.submit(epoch()));
  fake.fail_begin = false;
  fake.next_handle = 0;
  CHECK(!transport.submit(epoch()));
  fake.next_handle = 1;

  auto submitted = epoch();
  const std::string expected_body(submitted.request.post_data());
  CHECK(transport.submit(std::move(submitted)));
  const auto& request = fake.requests.back();
  CHECK(request.method == HTTP_METHOD_POST);
  CHECK(request.url == "https://retroachievements.org/dorequest.php");
  CHECK(request.body == expected_body);
  CHECK(request.headers.size() == 2);
  CHECK((request.headers[0] ==
          std::pair<std::string, std::string>{
              "Content-Type", "application/x-www-form-urlencoded"}));
  CHECK((request.headers[1] ==
          std::pair<std::string, std::string>{
              "User-Agent", "Dolphin/2606 (Android)"}));
  CHECK(request.timeout == PingTransport::kTimeoutMs);
  CHECK(request.response_cap == kMaxPingResponseBytes);
  CHECK(!transport.submit(epoch()));

  const std::string accepted = R"({"Success":true})";
  fake.deliver(HTTP_RESULT_OK, 200, &accepted);
  expect(sink, PingTransportOutcome::Response, PingResult::Accepted);
  CHECK(sink.completions.back().generation == 7);

  CHECK(transport.submit(epoch()));
  const auto current_handle = fake.requests.back().handle.value;
  const auto before_stale = sink.completions.size();
  fake.deliver(HTTP_RESULT_OK, 200, &accepted, sizeof(HttpResponseView),
               current_handle + 1);
  CHECK(sink.completions.size() == before_stale);
  fake.deliver(HTTP_RESULT_OK, 200, &accepted);
  CHECK(sink.completions.size() == before_stale + 1);

  response_matrix(transport, fake, sink);

  for (const std::uint32_t size :
       {0U, 1U, static_cast<std::uint32_t>(sizeof(HttpResponseView) - 1)}) {
    CHECK(transport.submit(epoch()));
    fake.deliver(HTTP_RESULT_OK, 200, nullptr, size);
    expect(sink, PingTransportOutcome::Ambiguous);
  }
  CHECK(transport.submit(epoch()));
  fake.deliver_null();
  expect(sink, PingTransportOutcome::Ambiguous);
  CHECK(transport.submit(epoch()));
  fake.deliver_custom(HTTP_RESULT_OK, nullptr, 1);
  expect(sink, PingTransportOutcome::Ambiguous);
  const std::uint8_t zero = 0;
  CHECK(transport.submit(epoch()));
  fake.deliver_custom(HTTP_RESULT_OK, &zero, 0);
  expect(sink, PingTransportOutcome::Ambiguous);

  const std::string too_large(kMaxPingResponseBytes + 1, 'x');
  CHECK(transport.submit(epoch()));
  fake.deliver(HTTP_RESULT_OK, 200, &too_large);
  expect(sink, PingTransportOutcome::Ambiguous);
  const std::string exact_limit(kMaxPingResponseBytes, 'x');
  CHECK(transport.submit(epoch()));
  fake.deliver(HTTP_RESULT_OK, 200, &exact_limit);
  expect(sink, PingTransportOutcome::Response, PingResult::InvalidResponse);

  CHECK(transport.submit(epoch()));
  const auto before_invalidate = sink.completions.size();
  const auto canceled_before = fake.canceled.size();
  transport.invalidate();
  CHECK(fake.canceled.size() == canceled_before + 1);
  fake.deliver(HTTP_RESULT_OK, 200, &accepted);
  CHECK(sink.completions.size() == before_invalidate);
  transport.invalidate();

  {
    PingTransport doomed(sink, context, service);
    CHECK(doomed.submit(epoch()));
  }
  fake.deliver(HTTP_RESULT_TIMEOUT);
  CHECK(sink.completions.size() == before_invalidate);

  BlockingSink blocking_sink;
  auto racing =
      std::make_unique<PingTransport>(blocking_sink, context, service);
  CHECK(racing->submit(epoch()));
  std::thread delivery([&fake, &accepted] {
    fake.deliver(HTTP_RESULT_OK, 200, &accepted);
  });
  {
    std::unique_lock lock(blocking_sink.mutex);
    blocking_sink.condition.wait(
        lock, [&blocking_sink] { return blocking_sink.entered; });
  }

  std::atomic<bool> destroy_finished = false;
  std::thread destroyer(
      [transport = std::move(racing), &destroy_finished]() mutable {
        transport.reset();
        destroy_finished.store(true);
      });
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  CHECK(!destroy_finished.load());
  {
    std::lock_guard lock(blocking_sink.mutex);
    blocking_sink.released = true;
  }
  blocking_sink.condition.notify_all();
  delivery.join();
  destroyer.join();
  CHECK(destroy_finished.load());

  return 0;
}
