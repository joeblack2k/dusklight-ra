#include "login_transport.hpp"

#include "registry_token.hpp"
#include "transport_endpoint.hpp"
#include "user_agent.hpp"

#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>

namespace dusk::ra::core {
namespace {

constexpr std::string_view kHttpsPrefix = "https://";
constexpr std::string_view kContentTypeName = "Content-Type";
constexpr std::string_view kContentTypeValue = "application/x-www-form-urlencoded";
constexpr std::string_view kUserAgentName = "User-Agent";
constexpr std::string_view kUserAgentValue = kRaUserAgent;

bool valid_url(std::string_view url) noexcept {
  if (url.size() < kHttpsPrefix.size() || url.size() > HTTP_URL_MAX_SIZE ||
      url.substr(0, kHttpsPrefix.size()) != kHttpsPrefix)
    return false;
  for (const unsigned char byte : url)
    if (byte < 0x21 || byte > 0x7e) return false;
  return true;
}

bool valid_request(const LoginTransportEpoch& epoch) noexcept {
  const std::string_view body = epoch.request.post_data();
  return epoch.generation != 0 && epoch.request.valid() && valid_url(epoch.request.url()) &&
         !body.empty() && body.size() <= HTTP_REQUEST_BODY_MAX_SIZE &&
         protocol::valid_login_post_data(body);
}

std::uintptr_t token_of(void* value) noexcept {
  return reinterpret_cast<std::uintptr_t>(value);
}

void* data_of(std::uintptr_t token) noexcept {
  return reinterpret_cast<void*>(token);
}

LoginTransportCompletion parse_completion(const HttpResponseView* response,
                                          std::uint64_t generation) noexcept {
  LoginTransportCompletion completion{.generation = generation};
  if (!response || response->struct_size < sizeof(HttpResponseView)) {
    completion.result = LoginTransportResult::Failed;
  } else if (response->result == HTTP_RESULT_UNAVAILABLE) {
    completion.result = LoginTransportResult::Unavailable;
  } else if (response->result == HTTP_RESULT_OK && response->body &&
             response->body_size <= protocol::kMaxLoginResponseBytes) {
    const auto parsed = protocol::parse_login_response(
        static_cast<int>(response->status_code),
        {reinterpret_cast<const char*>(response->body), response->body_size},
        completion.account);
    completion.result = parsed == protocol::ProtocolResult::Ok
                            ? LoginTransportResult::Success
                            : parsed == protocol::ProtocolResult::Rejected
                                  ? LoginTransportResult::Rejected
                                  : LoginTransportResult::Failed;
  } else {
    completion.result = LoginTransportResult::Failed;
  }
  return completion;
}

}  // namespace

struct LoginTransport::State {
  struct Current {
    std::uintptr_t token = 0;
    std::uint64_t handle = 0;
  };

  explicit State(LoginTransportSink& sink) noexcept : sink(sink) {}

  bool begin(std::uintptr_t token, std::uint64_t generation) noexcept {
    std::lock_guard lock(mutex);
    if (current.token != 0) return false;
    current = {token, 0};
    this->generation = generation;
    return true;
  }

  bool bind(std::uintptr_t token, std::uint64_t handle,
            std::optional<LoginTransportCompletion>& completion) noexcept {
    std::lock_guard lock(mutex);
    if (current.token != token || handle == 0) return false;
    current.handle = handle;
    if (!pending) return true;
    if (pending->first != handle) {
      pending.reset();
      return true;
    }
    completion = std::move(pending->second);
    pending.reset();
    current = {};
    generation = 0;
    completed_token = token;
    return true;
  }

  std::optional<Current> deactivate(std::uintptr_t token) noexcept {
    std::lock_guard lock(mutex);
    if (current.token != token) return std::nullopt;
    const Current result = current;
    current = {};
    pending.reset();
    generation = 0;
    completed_token = token;
    return result;
  }

  LoginTransportSink& sink;
  std::mutex mutex;
  Current current{};
  std::optional<std::pair<std::uint64_t, LoginTransportCompletion>> pending;
  std::uint64_t generation = 0;
  std::uintptr_t completed_token = 0;
};

struct LoginTransport::Registry {
  std::mutex mutex;
  std::map<std::uintptr_t, std::shared_ptr<State>> active;
  std::uintptr_t next_token = 1;

  std::uintptr_t add(const std::shared_ptr<State>& state) {
    std::lock_guard lock(mutex);
    const std::uintptr_t token = take_registry_token(next_token);
    if (token == 0) return 0;
    active.emplace(token, state);
    return token;
  }

  std::shared_ptr<State> find(std::uintptr_t token) {
    std::lock_guard lock(mutex);
    const auto iterator = active.find(token);
    return iterator == active.end() ? nullptr : iterator->second;
  }

  void remove(std::uintptr_t token) noexcept {
    std::lock_guard lock(mutex);
    active.erase(token);
  }
};

LoginTransport::Registry& LoginTransport::registry() {
  static auto* const value = new Registry;
  return *value;
}

LoginTransport::LoginTransport(LoginTransportSink& sink, ModContext* context,
                               const HttpService& http) noexcept
    : sink_(sink), context_(context), http_(http) {
  if (!context_ || http_.header.struct_size < sizeof(HttpService) ||
      http_.header.major_version != HTTP_SERVICE_MAJOR ||
      http_.header.minor_version < HTTP_SERVICE_MINOR || !http_.begin || !http_.cancel)
    return;
  try {
    state_ = std::make_shared<State>(sink_);
  } catch (...) {
  }
}

LoginTransport::~LoginTransport() {
  shutdown();
}

bool LoginTransport::ready() const noexcept {
  return static_cast<bool>(state_);
}

bool LoginTransport::submit(LoginTransportEpoch epoch) noexcept {
  if (!ready() || !valid_request(epoch)) return false;

  std::uintptr_t registry_token = 0;
  try {
    registry_token = registry().add(state_);
  } catch (...) {
    return false;
  }
  if (registry_token == 0 || !state_->begin(registry_token, epoch.generation)) {
    if (registry_token) registry().remove(registry_token);
    return false;
  }

  const HttpHeader headers[] = {
      {sizeof(HttpHeader), kContentTypeName.data(), kContentTypeName.size(),
       kContentTypeValue.data(), kContentTypeValue.size()},
      {sizeof(HttpHeader), kUserAgentName.data(), kUserAgentName.size(),
       kUserAgentValue.data(), kUserAgentValue.size()},
  };
  const std::string_view url = protocol::transport_endpoint();
  const std::string_view body = epoch.request.post_data();
  const HttpRequestDesc request = {
      sizeof(HttpRequestDesc), HTTP_METHOD_POST, url.data(), url.size(), headers, 2,
      reinterpret_cast<const std::uint8_t*>(body.data()), body.size(), kTimeoutMs,
      static_cast<std::uint32_t>(protocol::kMaxLoginResponseBytes)};
  HttpRequestHandle handle{};
  const ModResult result =
      http_.begin(context_, &request, complete, data_of(registry_token), &handle);
  if (result != MOD_OK || handle.value == 0) {
    state_->deactivate(registry_token);
    registry().remove(registry_token);
    return false;
  }
  std::optional<LoginTransportCompletion> completion;
  if (state_->bind(registry_token, handle.value, completion)) {
    if (!completion) return true;
    registry().remove(registry_token);
    state_->sink.post_login_completion(std::move(*completion));
    return true;
  }

  http_.cancel(context_, handle);
  registry().remove(registry_token);
  return false;
}

void LoginTransport::complete(ModContext*, HttpRequestHandle handle,
                              const HttpResponseView* response, void* data) noexcept {
  const std::uintptr_t token = token_of(data);
  if (token == 0) return;

  std::shared_ptr<State> state;
  try {
    state = registry().find(token);
  } catch (...) {
    return;
  }
  if (!state) return;

  LoginTransportCompletion completion;
  {
    std::lock_guard lock(state->mutex);
    if (state->current.token != token || handle.value == 0) return;
    if (state->current.handle == 0) {
      if (!state->pending)
        state->pending = std::make_pair(handle.value,
                                        parse_completion(response, state->generation));
      return;
    }
    if (state->current.handle != handle.value) return;
    completion = parse_completion(response, state->generation);
    state->current = {};
    state->generation = 0;
    state->completed_token = token;
  }
  registry().remove(token);
  state->sink.post_login_completion(std::move(completion));
}

void LoginTransport::cancel() noexcept {
  if (!state_) return;

  std::uintptr_t registry_token = 0;
  {
    std::lock_guard lock(state_->mutex);
    registry_token = state_->current.token;
  }
  if (registry_token == 0) return;

  const auto request = state_->deactivate(registry_token);
  registry().remove(registry_token);
  if (request && request->handle != 0)
    http_.cancel(context_, HttpRequestHandle{request->handle});
}

void LoginTransport::invalidate() noexcept {
  cancel();
}

void LoginTransport::shutdown() noexcept {
  cancel();
}

}  // namespace dusk::ra::core
