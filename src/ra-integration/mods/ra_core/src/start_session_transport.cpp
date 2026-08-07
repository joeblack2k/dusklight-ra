#include "start_session_transport.hpp"

#include <memory>
#include <map>
#include <mutex>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace dusk::ra::core {
namespace {

constexpr std::string_view kHttpsPrefix = "https://";
constexpr std::string_view kContentTypeName = "Content-Type";
constexpr std::string_view kContentTypeValue = "application/x-www-form-urlencoded";
constexpr std::string_view kUserAgentName = "User-Agent";
constexpr std::string_view kUserAgentValue = "Dusklight-RA-Core/0.1";

bool valid_url(std::string_view url) noexcept {
  if (url.size() < kHttpsPrefix.size() || url.size() > HTTP_URL_MAX_SIZE ||
      url.substr(0, kHttpsPrefix.size()) != kHttpsPrefix)
    return false;
  for (const unsigned char byte : url) {
    if (byte < 0x21 || byte > 0x7e) return false;
  }
  return true;
}

bool valid_request(const protocol::OwnedRequest& request) noexcept {
  const std::string_view body = request.post_data();
  return request.valid() && valid_url(request.url()) && body.size() <= HTTP_REQUEST_BODY_MAX_SIZE &&
         protocol::valid_start_session_post_data(body);
}

}  // namespace

struct StartSessionTransport::DispatchState {
  struct Request {
    std::uintptr_t token = 0;
    std::uint64_t handle = 0;
  };

  explicit DispatchState(SessionCore& core) noexcept : core(core) {}

  bool begin(std::uintptr_t token, std::uint64_t generation) noexcept {
    std::lock_guard<std::mutex> lock(mutex);
    if (current.token != 0) return false;
    current = {token, 0};
    generation_ = generation;
    return true;
  }

  bool bind(std::uintptr_t token, std::uint64_t handle) noexcept {
    std::lock_guard<std::mutex> lock(mutex);
    if (current.token != token || handle == 0) return false;
    current.handle = handle;
    return true;
  }

  std::optional<Request> deactivate(std::uintptr_t token) noexcept {
    std::lock_guard<std::mutex> lock(mutex);
    if (current.token != token) return std::nullopt;
    const Request request = current;
    current = {};
    generation_ = 0;
    return request;
  }

  bool complete(std::uintptr_t token, HttpRequestHandle handle,
                const HttpResponseView* response) noexcept {
    std::lock_guard<std::mutex> lock(mutex);
    if (current.token != token || current.handle != handle.value || handle.value == 0)
      return false;
    const std::uint64_t generation = generation_;
    current = {};
    generation_ = 0;

    if (!response || response->struct_size < sizeof(HttpResponseView) ||
        response->result != HTTP_RESULT_OK || response->body_size == 0 || !response->body) {
      core.post_start_session_completion(generation, 0, {});
      return true;
    }
    if (response->body_size > protocol::kMaxStartSessionResponseBytes) {
      core.post_start_session_completion(
          generation, static_cast<int>(response->status_code),
          {reinterpret_cast<const char*>(response->body), response->body_size});
      return true;
    }

    try {
      const std::string body(reinterpret_cast<const char*>(response->body), response->body_size);
      core.post_start_session_completion(generation, static_cast<int>(response->status_code), body);
    } catch (...) {
      core.post_start_session_completion(generation, 0, {});
    }
    return true;
  }

  void fail_closed(std::uint64_t generation) noexcept {
    core.post_start_session_completion(generation, 0, {});
  }

  SessionCore& core;
  std::mutex mutex;
  Request current;
  std::uint64_t generation_ = 0;
};

struct StartSessionTransport::DispatchRegistry {
  std::mutex mutex;
  std::map<std::uintptr_t, std::shared_ptr<DispatchState>> active;
  std::uintptr_t next_token = 1;

  std::uintptr_t add(const std::shared_ptr<DispatchState>& dispatch) {
    std::lock_guard<std::mutex> lock(mutex);
    if (next_token == 0) return 0;
    const std::uintptr_t token = next_token++;
    active.emplace(token, dispatch);
    return token;
  }

  std::shared_ptr<DispatchState> find(std::uintptr_t token) {
    std::lock_guard<std::mutex> lock(mutex);
    const auto iterator = active.find(token);
    return iterator == active.end() ? nullptr : iterator->second;
  }

  void remove(std::uintptr_t token) noexcept {
    std::lock_guard<std::mutex> lock(mutex);
    active.erase(token);
  }
};

namespace {
std::uintptr_t callback_token(void* user_data) noexcept {
  return reinterpret_cast<std::uintptr_t>(user_data);
}

void* callback_user_data(std::uintptr_t token) noexcept {
  return reinterpret_cast<void*>(token);
}

}  // namespace

StartSessionTransport::DispatchRegistry& StartSessionTransport::registry() {
  static auto* const registry = new DispatchRegistry;
  return *registry;
}

void StartSessionTransport::exhaust_registry_for_test() noexcept {
  std::lock_guard<std::mutex> lock(registry().mutex);
  registry().next_token = 0;
}

StartSessionTransport::StartSessionTransport(SessionCore& core, ModContext* context,
                                             const HttpService& http) noexcept
    : core_(core), context_(context), http_(http) {
  try {
    dispatch_ = std::make_shared<DispatchState>(core);
  } catch (...) {
  }
}

StartSessionTransport::~StartSessionTransport() {
  shutdown();
}

bool StartSessionTransport::submit(StartSessionEpoch epoch) noexcept {
  if (!dispatch_) {
    core_.post_start_session_completion(epoch.generation, 0, {});
    return false;
  }
  if (!http_.begin || !valid_request(epoch.request)) {
    dispatch_->fail_closed(epoch.generation);
    return false;
  }

  std::uintptr_t registration = 0;
  try {
    registration = registry().add(dispatch_);
  } catch (...) {
    dispatch_->fail_closed(epoch.generation);
    return false;
  }
  if (registration == 0) {
    dispatch_->fail_closed(epoch.generation);
    return false;
  }
  if (!dispatch_->begin(registration, epoch.generation)) {
    registry().remove(registration);
    return false;
  }

  const HttpHeader headers[] = {
      {sizeof(HttpHeader), kContentTypeName.data(), kContentTypeName.size(), kContentTypeValue.data(),
       kContentTypeValue.size()},
      {sizeof(HttpHeader), kUserAgentName.data(), kUserAgentName.size(), kUserAgentValue.data(),
       kUserAgentValue.size()},
  };
  const std::string_view url = epoch.request.url();
  const std::string_view body = epoch.request.post_data();
  const HttpRequestDesc request = {
      sizeof(HttpRequestDesc),
      HTTP_METHOD_POST,
      url.data(),
      url.size(),
      headers,
      sizeof(headers) / sizeof(headers[0]),
      reinterpret_cast<const std::uint8_t*>(body.data()),
      body.size(),
      kTimeoutMs,
      static_cast<std::uint32_t>(protocol::kMaxStartSessionResponseBytes),
  };
  HttpRequestHandle handle{};
  const ModResult result =
      http_.begin(context_, &request, on_http_completion, callback_user_data(registration), &handle);
  if (result != MOD_OK || handle.value == 0) {
    dispatch_->deactivate(registration);
    registry().remove(registration);
    dispatch_->fail_closed(epoch.generation);
    return false;
  }

  if (dispatch_->bind(registration, handle.value)) return true;
  if (http_.cancel) http_.cancel(context_, handle);
  registry().remove(registration);
  return false;
}

void StartSessionTransport::on_http_completion(ModContext*, HttpRequestHandle handle,
                                               const HttpResponseView* response,
                                               void* user_data) noexcept {
  const std::uintptr_t token = callback_token(user_data);
  if (token == 0) return;
  std::shared_ptr<DispatchState> dispatch;
  try {
    dispatch = registry().find(token);
  } catch (...) {
    return;
  }
  if (dispatch && dispatch->complete(token, handle, response)) registry().remove(token);
}

void StartSessionTransport::cancel_current() noexcept {
  if (!dispatch_) return;
  std::uintptr_t registration = 0;
  std::optional<DispatchState::Request> request;
  {
    std::lock_guard<std::mutex> lock(dispatch_->mutex);
    registration = dispatch_->current.token;
  }
  if (registration == 0) return;
  request = dispatch_->deactivate(registration);
  registry().remove(registration);
  if (request && request->handle != 0 && http_.cancel)
    http_.cancel(context_, HttpRequestHandle{request->handle});
}

void StartSessionTransport::invalidate() noexcept {
  cancel_current();
}

void StartSessionTransport::shutdown() noexcept {
  cancel_current();
}

}  // namespace dusk::ra::core
