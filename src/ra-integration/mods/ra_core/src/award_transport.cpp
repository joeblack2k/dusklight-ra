#include "award_transport.hpp"
#include "registry_token.hpp"
#include "user_agent.hpp"
#include "transport_endpoint.hpp"

#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace dusk::ra::core {
namespace {
constexpr std::string_view kPrefix = "https://";
constexpr std::string_view kType = "Content-Type";
constexpr std::string_view kTypeValue = "application/x-www-form-urlencoded";
constexpr std::string_view kAgent = "User-Agent";
constexpr std::string_view kAgentValue = kRaUserAgent;

bool valid_url(std::string_view url) noexcept {
  if (url.size() < kPrefix.size() || url.size() > HTTP_URL_MAX_SIZE ||
      url.substr(0, kPrefix.size()) != kPrefix) return false;
  for (unsigned char c : url) if (c < 0x21 || c > 0x7e) return false;
  return true;
}
bool valid(const AwardTransportEpoch& e) noexcept {
  const auto body = e.request.post_data();
  return e.generation != 0 && e.achievement_id != 0 && e.request.valid() &&
         valid_url(e.request.url()) && !body.empty() && body.size() <= protocol::kMaxAwardRequestBytes &&
         body.size() <= HTTP_REQUEST_BODY_MAX_SIZE && body.find('\0') == std::string_view::npos &&
         protocol::valid_award_post_data(body, e.achievement_id, e.seconds_since_unlock);
}
std::uintptr_t token_of(void* p) noexcept { return reinterpret_cast<std::uintptr_t>(p); }
void* data_of(std::uintptr_t t) noexcept { return reinterpret_cast<void*>(t); }
}  // namespace

struct AwardTransport::DispatchState {
  struct Current { std::uintptr_t token = 0; std::uint64_t handle = 0; };
  AwardTransportSink& sink;
  std::mutex mutex;
  Current current{};
  std::uint64_t generation = 0;
  std::uint32_t id = 0;
  explicit DispatchState(AwardTransportSink& sink) noexcept : sink(sink) {}

  bool begin(std::uintptr_t token, const AwardTransportEpoch& e) noexcept {
    std::lock_guard lock(mutex);
    if (current.token) return false;
    current = {token, 0}; generation = e.generation; id = e.achievement_id; return true;
  }
  bool bind(std::uintptr_t token, std::uint64_t handle) noexcept {
    std::lock_guard lock(mutex);
    if (current.token != token || !handle) return false;
    current.handle = handle; return true;
  }
  std::optional<Current> deactivate(std::uintptr_t token) noexcept {
    std::lock_guard lock(mutex);
    if (current.token != token) return std::nullopt;
    auto result = current; current = {}; generation = 0; id = 0; return result;
  }
  bool complete(std::uintptr_t token, HttpRequestHandle handle,
                const HttpResponseView* response) noexcept {
    std::lock_guard lock(mutex);
    if (current.token != token || current.handle != handle.value || !handle.value) return false;
    AwardTransportCompletion out{generation, id, AwardTransportOutcome::Ambiguous, {}};
    current = {}; generation = 0; id = 0;
    if (response && response->struct_size >= sizeof(HttpResponseView)) {
      switch (response->result) {
        case HTTP_RESULT_OK:
          if (response->body_size <= protocol::kMaxAwardResponseBytes &&
              (response->body_size == 0) == (response->body == nullptr)) {
            out.outcome = AwardTransportOutcome::Response;
            std::string_view body;
            if (response->body_size)
              body = {reinterpret_cast<const char*>(response->body), response->body_size};
            protocol::parse_award_response(out.achievement_id, static_cast<int>(response->status_code),
                                           body, out.response);
          }
          break;
        case HTTP_RESULT_UNAVAILABLE: out.outcome = AwardTransportOutcome::NotSent; break;
        case HTTP_RESULT_CANCELED:
        case HTTP_RESULT_RESPONSE_TOO_LARGE:
        case HTTP_RESULT_FAILED:
        case HTTP_RESULT_TIMEOUT: break;
        default: break;
      }
    }
    sink.post_award_completion(out);
    return true;
  }
};

struct AwardTransport::DispatchRegistry {
  std::mutex mutex;
  std::map<std::uintptr_t, std::shared_ptr<DispatchState>> active;
  std::uintptr_t next = 1;
  std::uintptr_t add(const std::shared_ptr<DispatchState>& state) {
    std::lock_guard lock(mutex);
    const auto t = take_registry_token(next);
    if (!t) return 0;
    active.emplace(t, state); return t;
  }
  std::shared_ptr<DispatchState> find(std::uintptr_t t) {
    std::lock_guard lock(mutex);
    auto i = active.find(t); return i == active.end() ? nullptr : i->second;
  }
  void remove(std::uintptr_t t) noexcept { std::lock_guard lock(mutex); active.erase(t); }
};
AwardTransport::DispatchRegistry& AwardTransport::registry() {
  static auto* r = new DispatchRegistry; return *r;
}

AwardTransport::AwardTransport(AwardTransportSink& sink, ModContext* context,
                               const HttpService& http) noexcept
    : sink_(sink), context_(context), http_(http) {
  try { dispatch_ = std::make_shared<DispatchState>(sink_); } catch (...) {}
}
AwardTransport::~AwardTransport() { shutdown(); }

bool AwardTransport::submit(AwardTransportEpoch epoch) noexcept {
  if (!dispatch_ || !http_.begin || !valid(epoch)) return false;
  std::uintptr_t token = 0;
  try { token = registry().add(dispatch_); } catch (...) { return false; }
  if (!token || !dispatch_->begin(token, epoch)) { if (token) registry().remove(token); return false; }
  const HttpHeader headers[] = {
      {sizeof(HttpHeader), kType.data(), kType.size(), kTypeValue.data(), kTypeValue.size()},
      {sizeof(HttpHeader), kAgent.data(), kAgent.size(), kAgentValue.data(), kAgentValue.size()}};
  const auto url = protocol::transport_endpoint(); const auto body = epoch.request.post_data();
  const HttpRequestDesc desc{sizeof(HttpRequestDesc), HTTP_METHOD_POST, url.data(), url.size(),
      headers, 2, reinterpret_cast<const std::uint8_t*>(body.data()), body.size(), kTimeoutMs,
      static_cast<std::uint32_t>(protocol::kMaxAwardResponseBytes)};
  HttpRequestHandle handle{};
  const auto result = http_.begin(context_, &desc, on_http_completion, data_of(token), &handle);
  if (result != MOD_OK || !handle.value) {
    dispatch_->deactivate(token); registry().remove(token); return false;
  }
  if (dispatch_->bind(token, handle.value)) return true;
  if (http_.cancel) http_.cancel(context_, handle);
  dispatch_->deactivate(token); registry().remove(token); return false;
}
void AwardTransport::on_http_completion(ModContext*, HttpRequestHandle h,
                                        const HttpResponseView* r, void* data) noexcept {
  const auto t = token_of(data); if (!t) return;
  std::shared_ptr<DispatchState> d;
  try { d = registry().find(t); } catch (...) { return; }
  if (d && d->complete(t, h, r)) registry().remove(t);
}
void AwardTransport::cancel_current() noexcept {
  if (!dispatch_) return;
  std::uintptr_t token = 0;
  { std::lock_guard lock(dispatch_->mutex); token = dispatch_->current.token; }
  if (!token) return;
  const auto request = dispatch_->deactivate(token); registry().remove(token);
  if (request && request->handle && http_.cancel)
    http_.cancel(context_, HttpRequestHandle{request->handle});
}
void AwardTransport::invalidate() noexcept { cancel_current(); }
void AwardTransport::shutdown() noexcept { cancel_current(); }
}  // namespace dusk::ra::core
