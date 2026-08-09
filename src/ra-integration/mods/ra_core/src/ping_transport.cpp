#include "ping_transport.hpp"
#include "transport_endpoint.hpp"
#include "registry_token.hpp"
#include "user_agent.hpp"
#include <map>
#include <mutex>
#include <optional>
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
      url.substr(0, kPrefix.size()) != kPrefix)
    return false;
  for (const unsigned char c : url)
    if (c < 0x21 || c > 0x7e) return false;
  return true;
}

bool valid(const PingTransportEpoch& epoch) noexcept {
  const auto body = epoch.request.post_data();
  return epoch.generation != 0 && epoch.request.valid() &&
         valid_url(epoch.request.url()) && !body.empty() &&
         body.size() <= protocol::kMaxPingRequestBytes &&
         body.size() <= HTTP_REQUEST_BODY_MAX_SIZE &&
         body.find('\0') == std::string_view::npos &&
         protocol::valid_ping_post_data(body);
}

std::uintptr_t token_of(void* data) noexcept {
  return reinterpret_cast<std::uintptr_t>(data);
}

void* data_of(std::uintptr_t token) noexcept {
  return reinterpret_cast<void*>(token);
}

}  // namespace

struct PingTransport::DispatchState {
  struct Current {
    std::uintptr_t token = 0;
    std::uint64_t handle = 0;
  };

  PingTransportSink& sink;
  std::mutex mutex;
  Current current{};
  std::uint64_t generation = 0;

  explicit DispatchState(PingTransportSink& sink) noexcept : sink(sink) {}

  bool begin(std::uintptr_t token, std::uint64_t next_generation) noexcept {
    std::lock_guard lock(mutex);
    if (current.token) return false;
    current = {token, 0};
    generation = next_generation;
    return true;
  }

  bool bind(std::uintptr_t token, std::uint64_t handle) noexcept {
    std::lock_guard lock(mutex);
    if (current.token != token || !handle) return false;
    current.handle = handle;
    return true;
  }

  std::optional<Current> deactivate(std::uintptr_t token) noexcept {
    std::lock_guard lock(mutex);
    if (current.token != token) return std::nullopt;
    const auto result = current;
    current = {};
    generation = 0;
    return result;
  }

  bool complete(std::uintptr_t token, HttpRequestHandle handle,
                const HttpResponseView* response) noexcept {
    std::lock_guard lock(mutex);
    if (current.token != token || current.handle != handle.value ||
        !handle.value)
      return false;

    PingTransportCompletion out{generation, PingTransportOutcome::Ambiguous, {}};
    current = {};
    generation = 0;
    if (response && response->struct_size >= sizeof(HttpResponseView)) {
      if (response->result == HTTP_RESULT_UNAVAILABLE) {
        out.outcome = PingTransportOutcome::NotSent;
      } else if (
          response->result == HTTP_RESULT_OK &&
          response->body_size <= protocol::kMaxPingResponseBytes &&
          (response->body_size == 0) == (response->body == nullptr)) {
        out.outcome = PingTransportOutcome::Response;
        std::string_view body;
        if (response->body_size) {
          body = {reinterpret_cast<const char*>(response->body),
                  response->body_size};
        }
        protocol::parse_ping_response(
            static_cast<int>(response->status_code), body, out.response);
      }
    }
    sink.post_ping_completion(out);
    return true;
  }
};

struct PingTransport::DispatchRegistry {
  std::mutex mutex;
  std::map<std::uintptr_t, std::shared_ptr<DispatchState>> active;
  std::uintptr_t next = 1;

  std::uintptr_t add(const std::shared_ptr<DispatchState>& state) {
    std::lock_guard lock(mutex);
    const auto token = take_registry_token(next);
    if (!token) return 0;
    active.emplace(token, state);
    return token;
  }

  std::shared_ptr<DispatchState> find(std::uintptr_t token) {
    std::lock_guard lock(mutex);
    const auto it = active.find(token);
    return it == active.end() ? nullptr : it->second;
  }

  void remove(std::uintptr_t token) noexcept {
    std::lock_guard lock(mutex);
    active.erase(token);
  }
};

PingTransport::DispatchRegistry& PingTransport::registry() {
  static auto* registry = new DispatchRegistry;
  return *registry;
}

PingTransport::PingTransport(PingTransportSink& sink, ModContext* context,
                             const HttpService& http) noexcept
    : sink_(sink), context_(context), http_(http) {
  try {
    dispatch_ = std::make_shared<DispatchState>(sink_);
  } catch (...) {
  }
}

PingTransport::~PingTransport() { shutdown(); }

bool PingTransport::ready() const noexcept {
  return static_cast<bool>(dispatch_) && http_.begin != nullptr;
}

bool PingTransport::submit(PingTransportEpoch epoch) noexcept {
  if (!ready() || !valid(epoch)) return false;

  std::uintptr_t registry_token = 0;
  try {
    registry_token = registry().add(dispatch_);
  } catch (...) {
    return false;
  }
  if (!registry_token ||
      !dispatch_->begin(registry_token, epoch.generation)) {
    if (registry_token) registry().remove(registry_token);
    return false;
  }

  const auto url = protocol::transport_endpoint();
  const auto body = epoch.request.post_data();
  const HttpHeader headers[] = {
      {sizeof(HttpHeader), kType.data(), kType.size(), kTypeValue.data(),
       kTypeValue.size()},
      {sizeof(HttpHeader), kAgent.data(), kAgent.size(), kAgentValue.data(),
       kAgentValue.size()}};
  const HttpRequestDesc desc{
      sizeof(HttpRequestDesc),
      HTTP_METHOD_POST,
      url.data(),
      url.size(),
      headers,
      2,
      reinterpret_cast<const std::uint8_t*>(body.data()),
      body.size(),
      kTimeoutMs,
      static_cast<std::uint32_t>(protocol::kMaxPingResponseBytes)};
  HttpRequestHandle handle{};
  const auto result = http_.begin(context_, &desc, on_http_completion,
                                  data_of(registry_token), &handle);
  if (result != MOD_OK || !handle.value) {
    dispatch_->deactivate(registry_token);
    registry().remove(registry_token);
    return false;
  }
  if (dispatch_->bind(registry_token, handle.value)) return true;

  if (http_.cancel) http_.cancel(context_, handle);
  dispatch_->deactivate(registry_token);
  registry().remove(registry_token);
  return false;
}

void PingTransport::on_http_completion(
    ModContext*, HttpRequestHandle handle, const HttpResponseView* response,
    void* data) noexcept {
  const auto token = token_of(data);
  if (!token) return;
  std::shared_ptr<DispatchState> dispatch;
  try {
    dispatch = registry().find(token);
  } catch (...) {
    return;
  }
  if (dispatch && dispatch->complete(token, handle, response))
    registry().remove(token);
}

void PingTransport::cancel_current() noexcept {
  if (!dispatch_) return;
  std::uintptr_t registry_token = 0;
  {
    std::lock_guard lock(dispatch_->mutex);
    registry_token = dispatch_->current.token;
  }
  if (!registry_token) return;
  const auto request = dispatch_->deactivate(registry_token);
  registry().remove(registry_token);
  if (request && request->handle && http_.cancel)
    http_.cancel(context_, HttpRequestHandle{request->handle});
}

void PingTransport::invalidate() noexcept { cancel_current(); }

void PingTransport::shutdown() noexcept { cancel_current(); }

}  // namespace dusk::ra::core
