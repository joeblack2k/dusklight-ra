#include "login_transport.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

using namespace dusk::ra::core;

namespace {
int check_failures = 0;

void check(bool value, const char* expression, int line) {
  if (!value) {
    std::fprintf(stderr, "CHECK failed at line %d: %s\n", line, expression);
    ++check_failures;
  }
}

#define CHECK(value) check((value), #value, __LINE__)

ModContext* const kContext = reinterpret_cast<ModContext*>(static_cast<std::uintptr_t>(1));

struct Sink final : LoginTransportSink {
  int calls = 0;
  LoginTransportCompletion last{};
  void post_login_completion(LoginTransportCompletion completion) noexcept override {
    ++calls;
    last = std::move(completion);
  }
};

struct FakeHttp {
  static FakeHttp* current;
  HttpService service{};
  HttpRequestHandle handle{7};
  HttpCompletionFn callback = nullptr;
  void* data = nullptr;
  std::string url;
  std::string body;
  std::string header_names[2];
  std::string header_values[2];
  int begins = 0;
  int cancels = 0;
  ModResult begin_result = MOD_OK;
  bool synchronous = false;
  HttpRequestHandle synchronous_handle{};

  ~FakeHttp() {
    volatile char* cursor = body.empty() ? nullptr : body.data();
    for (std::size_t i = 0; cursor && i < body.size(); ++i) cursor[i] = 0;
  }

  static ModResult begin(ModContext*, const HttpRequestDesc* request, HttpCompletionFn callback,
                         void* data, HttpRequestHandle* out) {
    current->callback = callback;
    current->data = data;
    current->url.assign(request->url, request->url_size);
    current->body.assign(reinterpret_cast<const char*>(request->body), request->body_size);
    CHECK(request->header_count == 2);
    for (std::size_t i = 0; i < request->header_count; ++i) {
      current->header_names[i].assign(request->headers[i].name, request->headers[i].name_size);
      current->header_values[i].assign(request->headers[i].value,
                                       request->headers[i].value_size);
    }
    ++current->begins;
    *out = current->handle;
    if (current->begin_result != MOD_OK) return current->begin_result;
    if (current->synchronous)
      current->callback(kContext, current->synchronous_handle.value ? current->synchronous_handle
                                                                     : *out,
                        nullptr, current->data);
    return MOD_OK;
  }
  static ModResult cancel(ModContext*, HttpRequestHandle) {
    ++current->cancels;
    return MOD_OK;
  }
  FakeHttp() {
    service.header = {sizeof(HttpService), HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR};
    service.begin = begin;
    service.cancel = cancel;
    current = this;
  }
  void deliver(HttpResult result, const char* response_body = nullptr,
               std::size_t size = 0, HttpRequestHandle delivered = {}) {
    const HttpResponseView response{sizeof(HttpResponseView), result, 200, nullptr, 0,
                                    reinterpret_cast<const std::uint8_t*>(response_body), size};
    callback(kContext, delivered.value ? delivered : handle, &response, data);
  }
  void deliver(const HttpResponseView* response) {
    callback(kContext, handle, response, data);
  }
};

FakeHttp* FakeHttp::current = nullptr;

protocol::OwnedRequest request() {
  protocol::OwnedRequest value;
  CHECK(protocol::build_login_request("synthetic-user", "synthetic-password", value) ==
         protocol::ProtocolResult::Ok);
  return value;
}
}  // namespace

int main() {
  FakeHttp fake;
  Sink sink;
  LoginTransport transport(sink, kContext, fake.service);
  CHECK(transport.ready());
  fake.service.header.minor_version = HTTP_SERVICE_MINOR + 1;
  LoginTransport forward_minor(sink, kContext, fake.service);
  CHECK(forward_minor.ready());
  fake.service.header.minor_version = HTTP_SERVICE_MINOR - 1;
  LoginTransport old_minor(sink, kContext, fake.service);
  CHECK(!old_minor.ready());
  fake.service.header.minor_version = HTTP_SERVICE_MINOR;
  fake.service.header.struct_size = sizeof(HttpService) - 1;
  LoginTransport short_service(sink, kContext, fake.service);
  CHECK(!short_service.ready());
  fake.service.header.struct_size = sizeof(HttpService);

  protocol::OwnedRequest first = request();
  CHECK(transport.submit({1, std::move(first)}));
  CHECK(fake.begins == 1);
  CHECK(fake.url.rfind("https://", 0) == 0);
  CHECK(fake.body.size() <= HTTP_REQUEST_BODY_MAX_SIZE);
  CHECK(fake.header_names[0] == "Content-Type");
  CHECK(fake.header_values[0] == "application/x-www-form-urlencoded");
  CHECK(fake.header_names[1] == "User-Agent");
  CHECK(fake.header_values[1] == "Dolphin/2606 (Android)");
  CHECK(!transport.submit({2, request()}));
  CHECK(fake.begins == 1);

  const char response[] = R"({"Success":true,"User":"user","Token":"token"})";
  fake.deliver(HTTP_RESULT_OK, response, sizeof(response) - 1);
  CHECK(sink.calls == 1 && sink.last.result == LoginTransportResult::Success);
  CHECK(sink.last.generation == 1);

  fake.begin_result = MOD_ERROR;
  CHECK(!transport.submit({2, request()}));
  fake.begin_result = MOD_OK;
  fake.handle = {};
  CHECK(!transport.submit({2, request()}));
  fake.handle = HttpRequestHandle{7};
  fake.synchronous = true;
  CHECK(transport.submit({7, request()}));
  CHECK(sink.calls == 2 && sink.last.generation == 7);
  CHECK(fake.cancels == 0);
  fake.synchronous = false;

  fake.handle = HttpRequestHandle{12};
  fake.synchronous = true;
  fake.synchronous_handle = HttpRequestHandle{99};
  CHECK(transport.submit({14, request()}));
  CHECK(sink.calls == 2);
  fake.synchronous = false;
  fake.synchronous_handle = {};
  fake.deliver(HTTP_RESULT_OK, response, sizeof(response) - 1, HttpRequestHandle{99});
  CHECK(sink.calls == 2);
  fake.deliver(HTTP_RESULT_OK, response, sizeof(response) - 1, HttpRequestHandle{12});
  CHECK(sink.calls == 3 && sink.last.generation == 14);

  CHECK(transport.submit({15, request()}));
  transport.invalidate();
  CHECK(transport.submit({16, request()}));
  transport.invalidate();

  int expected_calls = 3;
  for (const HttpResult result : {HTTP_RESULT_UNAVAILABLE, HTTP_RESULT_TIMEOUT,
                                  HTTP_RESULT_FAILED, HTTP_RESULT_CANCELED,
                                  HTTP_RESULT_RESPONSE_TOO_LARGE}) {
    CHECK(transport.submit({3, request()}));
    fake.deliver(result);
    CHECK(sink.calls == ++expected_calls);
    CHECK(sink.last.result == (result == HTTP_RESULT_UNAVAILABLE
                                    ? LoginTransportResult::Unavailable
                                    : LoginTransportResult::Failed));
  }

  CHECK(transport.submit({4, request()}));
  fake.deliver(HTTP_RESULT_OK, response, sizeof(response) - 1, HttpRequestHandle{99});
  CHECK(sink.calls == expected_calls);
  fake.deliver(HTTP_RESULT_OK, response, sizeof(response) - 1);
  CHECK(sink.calls == ++expected_calls);

  const char rejected[] = R"({"Success":false,"Error":"Rejected"})";
  CHECK(transport.submit({8, request()}));
  fake.deliver(HTTP_RESULT_OK, rejected, sizeof(rejected) - 1);
  CHECK(sink.calls == ++expected_calls);
  CHECK(sink.last.result == LoginTransportResult::Rejected);

  CHECK(transport.submit({9, request()}));
  fake.deliver(nullptr);
  CHECK(sink.calls == ++expected_calls);
  CHECK(sink.last.result == LoginTransportResult::Failed);

  HttpResponseView malformed{sizeof(HttpResponseView) - 1, HTTP_RESULT_OK, 200, nullptr, 0,
                             nullptr, 0};
  CHECK(transport.submit({10, request()}));
  fake.deliver(&malformed);
  CHECK(sink.calls == ++expected_calls);
  CHECK(sink.last.result == LoginTransportResult::Failed);

  malformed.struct_size = sizeof(HttpResponseView);
  malformed.body_size = 1;
  CHECK(transport.submit({11, request()}));
  fake.deliver(&malformed);
  CHECK(sink.calls == ++expected_calls);
  CHECK(sink.last.result == LoginTransportResult::Failed);

  malformed.body = reinterpret_cast<const std::uint8_t*>(response);
  malformed.body_size = 0;
  CHECK(transport.submit({12, request()}));
  fake.deliver(&malformed);
  CHECK(sink.calls == ++expected_calls);
  CHECK(sink.last.result == LoginTransportResult::Failed);

  malformed.body_size = protocol::kMaxLoginResponseBytes + 1;
  CHECK(transport.submit({13, request()}));
  fake.deliver(&malformed);
  CHECK(sink.calls == ++expected_calls);
  CHECK(sink.last.result == LoginTransportResult::Failed);

  CHECK(transport.submit({5, request()}));
  transport.invalidate();
  CHECK(fake.cancels == 3);
  fake.deliver(HTTP_RESULT_OK, response, sizeof(response) - 1);
  CHECK(sink.calls == expected_calls);
  CHECK(transport.submit({6, request()}));
  transport.shutdown();

  HttpService missing = fake.service;
  missing.cancel = nullptr;
  LoginTransport not_ready(sink, kContext, missing);
  CHECK(!not_ready.ready());
  LoginTransport null_context(sink, nullptr, fake.service);
  CHECK(!null_context.ready());
  return check_failures == 0 ? 0 : 1;
}
