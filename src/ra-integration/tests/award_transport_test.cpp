#include "award_transport.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using namespace dusk::ra::core;
using namespace dusk::ra::core::protocol;

namespace {
int checks = 0;
bool check(bool value, const char* expression) {
  ++checks; if (!value) std::fprintf(stderr, "CHECK failed: %s\n", expression); return value;
}
#define CHECK(x) do { if (!check((x), #x)) return 1; } while (false)
alignas(std::max_align_t) unsigned char context_bytes[8];
ModContext* context = reinterpret_cast<ModContext*>(context_bytes);

struct Fake {
  struct Request { HttpRequestHandle handle{}; HttpCompletionFn cb{}; void* data{}; std::string url, body; };
  static Fake* active;
  std::vector<Request> requests;
  bool fail = false; std::uint64_t next = 1;
  static ModResult begin(ModContext* c, const HttpRequestDesc* d, HttpCompletionFn cb,
                          void* data, HttpRequestHandle* out) {
    auto& f = *active; if (c != context) return MOD_ERROR;
    if (f.fail) return MOD_ERROR;
    Request r{{f.next++}, cb, data, {d->url, d->url_size},
              {reinterpret_cast<const char*>(d->body), d->body_size}};
    f.requests.push_back(std::move(r)); *out = f.requests.back().handle; return MOD_OK;
  }
  static ModResult cancel(ModContext*, HttpRequestHandle) { return MOD_OK; }
  void deliver(HttpResult result, std::uint32_t status, const std::string* body = nullptr,
               std::uint32_t size = sizeof(HttpResponseView), std::uint64_t handle = 0) {
    auto& r = requests.back();
    HttpResponseView response{size, result, status, nullptr, 0, nullptr, 0};
    if (body) { response.body = reinterpret_cast<const std::uint8_t*>(body->data()); response.body_size = body->size(); }
    r.cb(context, HttpRequestHandle{handle ? handle : r.handle.value}, &response, r.data);
  }
};
Fake* Fake::active = nullptr;

struct Sink : AwardTransportSink {
  std::vector<AwardTransportCompletion> completions;
  void post_award_completion(AwardTransportCompletion c) noexcept override {
    completions.push_back(c);
  }
};

AwardTransportEpoch epoch() {
  AwardTransportEpoch e{7, 101, 12, {}};
  if (!check(build_award_request({{"user", "token"}, {kAwardGameId, kAwardGameHash},
                                  e.achievement_id, e.seconds_since_unlock}, e.request) == ProtocolResult::Ok,
             "build_award_request")) return {};
  return e;
}
}  // namespace

int main() {
  Fake fake; Fake::active = &fake;
  HttpService service{SERVICE_HEADER(HttpService, HTTP_SERVICE_MAJOR, HTTP_SERVICE_MINOR),
                      Fake::begin, Fake::cancel};
  Sink sink;
  {
    AwardTransport transport(sink, context, service);
    auto e = epoch(); const std::string body(e.request.post_data());
    CHECK(transport.submit(std::move(e)));
    CHECK(fake.requests.size() == 1);
    CHECK(fake.requests[0].body == body);
    CHECK(fake.requests[0].url == "https://retroachievements.org/dorequest.php");
    CHECK(transport.submit(epoch()) == false);
    const std::string response =
        "{\"Success\":1,\"Score\":12,\"SoftcoreScore\":8,\"AchievementID\":101,\"AchievementsRemaining\":4}";
    fake.deliver(HTTP_RESULT_OK, 200, &response);
    CHECK(sink.completions.size() == 1);
    CHECK(sink.completions[0].outcome == AwardTransportOutcome::Response);
    CHECK(sink.completions[0].generation == 7 && sink.completions[0].achievement_id == 101);
    CHECK(sink.completions[0].response.result == AwardResult::Awarded);
    CHECK(transport.submit(epoch()));
    fake.deliver(HTTP_RESULT_UNAVAILABLE, 0);
    CHECK(sink.completions.size() == 2 &&
          sink.completions.back().outcome == AwardTransportOutcome::NotSent);
    CHECK(transport.submit(epoch()));
    fake.deliver(HTTP_RESULT_TIMEOUT, 0);
    CHECK(sink.completions.size() == 3 &&
          sink.completions.back().outcome == AwardTransportOutcome::Ambiguous);
    CHECK(transport.submit(epoch()));
    transport.invalidate();
    CHECK(sink.completions.size() == 3);
    fake.deliver(HTTP_RESULT_FAILED, 0);
    CHECK(sink.completions.size() == 3);
    transport.shutdown(); transport.shutdown();
    AwardTransportEpoch invalid{};
    CHECK(!transport.submit(std::move(invalid)));
  }
  CHECK(checks > 0);
  std::printf("award transport checks: %d\n", checks);
  return 0;
}
