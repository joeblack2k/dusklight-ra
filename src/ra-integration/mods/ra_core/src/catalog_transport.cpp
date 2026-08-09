#include "catalog_transport.hpp"
#include "transport_endpoint.hpp"
#include "registry_token.hpp"
#include "user_agent.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace dusk::ra::core {
namespace {
constexpr std::string_view kContentTypeName = "Content-Type";
constexpr std::string_view kContentTypeValue = "application/x-www-form-urlencoded";
constexpr std::string_view kUserAgentName = "User-Agent";
constexpr std::string_view kUserAgentValue = kRaUserAgent;
constexpr std::uint32_t kTimeoutMs = 15000;
bool valid_url(std::string_view url) noexcept {
  return url.size() >= 8 && url.size() <= HTTP_URL_MAX_SIZE &&
         url.substr(0, 8) == "https://" &&
         std::all_of(url.begin(), url.end(), [](unsigned char c) { return c >= 0x21 && c <= 0x7e; });
}
}

struct CatalogTransport::DispatchState {
  struct Request { std::uintptr_t token = 0; std::uint64_t handle = 0; };
  explicit DispatchState(SessionOrchestrator& o) noexcept : orchestrator(o) {}
  bool begin(std::uintptr_t token, std::uint64_t generation) noexcept {
    std::lock_guard<std::mutex> lock(mutex);
    if (current.token) return false;
    current = {token, 0}; generation_ = generation; return true;
  }
  bool bind(std::uintptr_t token, std::uint64_t handle) noexcept {
    std::lock_guard<std::mutex> lock(mutex);
    return current.token == token && handle && (current.handle = handle);
  }
  std::optional<Request> deactivate(std::uintptr_t token) noexcept {
    std::lock_guard<std::mutex> lock(mutex);
    if (current.token != token) return std::nullopt;
    Request result = current; current = {}; generation_ = 0; return result;
  }
  bool complete(std::uintptr_t token, HttpRequestHandle handle,
                const HttpResponseView* response) noexcept {
    std::lock_guard<std::mutex> lock(mutex);
    if (current.token != token || current.handle != handle.value || !handle.value) return false;
    const auto generation = generation_; current = {}; generation_ = 0;
    CatalogTransportResult result = CatalogTransportResult::Canceled;
    int status = 0; std::string_view body;
    if (response && response->struct_size >= sizeof(HttpResponseView)) {
      status = static_cast<int>(response->status_code);
      switch (response->result) {
        case HTTP_RESULT_OK: result = CatalogTransportResult::Response; break;
        case HTTP_RESULT_UNAVAILABLE: result = CatalogTransportResult::Unavailable; break;
        case HTTP_RESULT_TIMEOUT: result = CatalogTransportResult::Timeout; break;
        case HTTP_RESULT_CANCELED: result = CatalogTransportResult::Canceled; break;
        case HTTP_RESULT_FAILED: result = CatalogTransportResult::Failed; break;
        default: break;
      }
      if (response->body_size && !response->body) {
        result = CatalogTransportResult::Canceled;
      } else if (response->body_size) {
        body = {reinterpret_cast<const char*>(response->body), response->body_size};
      }
    }
    orchestrator.post_catalog_completion(generation, result, status, body);
    return true;
  }
  void fail(std::uint64_t generation) noexcept {
    orchestrator.post_catalog_completion(generation, CatalogTransportResult::Canceled, 0, {});
  }
  SessionOrchestrator& orchestrator;
  std::mutex mutex;
  Request current;
  std::uint64_t generation_ = 0;
};

struct CatalogTransport::DispatchRegistry {
  std::mutex mutex;
  std::map<std::uintptr_t, std::shared_ptr<DispatchState>> active;
  std::uintptr_t next_token = 1;
  std::uintptr_t add(const std::shared_ptr<DispatchState>& d) {
    std::lock_guard<std::mutex> lock(mutex);
    auto token = take_registry_token(next_token); if (!token) return 0;
    active.emplace(token, d); return token;
  }
  std::shared_ptr<DispatchState> find(std::uintptr_t token) {
    std::lock_guard<std::mutex> lock(mutex);
    auto it = active.find(token); return it == active.end() ? nullptr : it->second;
  }
  void remove(std::uintptr_t token) noexcept {
    std::lock_guard<std::mutex> lock(mutex); active.erase(token);
  }
};

CatalogTransport::DispatchRegistry& CatalogTransport::registry() {
  static auto* registry = new DispatchRegistry; return *registry;
}
CatalogTransport::CatalogTransport(SessionOrchestrator& o, ModContext* c,
                                   const HttpService& h) noexcept
    : orchestrator_(o), context_(c), http_(h) {
  try { dispatch_ = std::make_shared<DispatchState>(o); } catch (...) {}
}
CatalogTransport::~CatalogTransport() { shutdown(); }
bool CatalogTransport::submit(CatalogEpoch epoch) noexcept {
  if (!dispatch_ || !http_.begin || !valid_url(epoch.request.url) ||
      epoch.request.post_data.size() > HTTP_REQUEST_BODY_MAX_SIZE ||
      !protocol::valid_fetch_game_sets_post_data(epoch.request.post_data)) {
    if (dispatch_) dispatch_->fail(epoch.generation); return false;
  }
  std::uintptr_t token = 0;
  try { token = registry().add(dispatch_); } catch (...) { dispatch_->fail(epoch.generation); return false; }
  if (!token || !dispatch_->begin(token, epoch.generation)) { registry().remove(token); return false; }
  const auto headers = std::array<HttpHeader, 2>{
      HttpHeader{sizeof(HttpHeader), kContentTypeName.data(), kContentTypeName.size(),
                 kContentTypeValue.data(), kContentTypeValue.size()},
      HttpHeader{sizeof(HttpHeader), kUserAgentName.data(), kUserAgentName.size(),
                 kUserAgentValue.data(), kUserAgentValue.size()}};
  const auto& body = epoch.request.post_data;
  const auto url = protocol::transport_endpoint();
  const HttpRequestDesc request{sizeof(HttpRequestDesc), HTTP_METHOD_POST, url.data(), url.size(),
      headers.data(), headers.size(), reinterpret_cast<const std::uint8_t*>(body.data()), body.size(),
      kTimeoutMs, static_cast<std::uint32_t>(protocol::kMaxCatalogResponseBytes)};
  HttpRequestHandle handle{};
  if (http_.begin(context_, &request, on_http_completion, reinterpret_cast<void*>(token), &handle) != MOD_OK ||
      !handle.value || !dispatch_->bind(token, handle.value)) {
    if (handle.value && http_.cancel) http_.cancel(context_, handle);
    dispatch_->deactivate(token); registry().remove(token); dispatch_->fail(epoch.generation); return false;
  }
  return true;
}
void CatalogTransport::on_http_completion(ModContext*, HttpRequestHandle handle,
                                           const HttpResponseView* response, void* data) noexcept {
  auto token = reinterpret_cast<std::uintptr_t>(data); if (!token) return;
  try {
    auto dispatch = registry().find(token);
    if (dispatch && dispatch->complete(token, handle, response)) registry().remove(token);
  } catch (...) {
  }
}
void CatalogTransport::invalidate() noexcept { shutdown(); }
void CatalogTransport::shutdown() noexcept {
  if (!dispatch_) return;
  std::uintptr_t token = 0; { std::lock_guard<std::mutex> lock(dispatch_->mutex); token = dispatch_->current.token; }
  if (!token) return;
  auto request = dispatch_->deactivate(token); registry().remove(token);
  if (request && request->handle && http_.cancel) http_.cancel(context_, HttpRequestHandle{request->handle});
}
}  // namespace dusk::ra::core
