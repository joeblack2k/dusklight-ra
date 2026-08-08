#pragma once
#include "account_state.hpp"
#include "protocol/login_protocol.hpp"
#include "mods/svc/http.h"
#include <cstdint>
#include <memory>

namespace dusk::ra::core {
enum class LoginTransportResult { Success, Rejected, Unavailable, Failed };
struct LoginTransportCompletion { std::uint64_t generation{}; LoginTransportResult result{LoginTransportResult::Failed}; AccountRecord account{}; };
class LoginTransportSink { public: virtual ~LoginTransportSink() = default; virtual void post_login_completion(LoginTransportCompletion) noexcept = 0; };
struct LoginTransportEpoch { std::uint64_t generation{}; protocol::OwnedRequest request; };
class LoginTransport {
 public:
  static constexpr std::uint32_t kTimeoutMs = 15000;
  LoginTransport(LoginTransportSink&, ModContext*, const HttpService&) noexcept; ~LoginTransport();
  LoginTransport(const LoginTransport&) = delete; LoginTransport& operator=(const LoginTransport&) = delete;
  bool ready() const noexcept;
  bool submit(LoginTransportEpoch) noexcept;
  void invalidate() noexcept;
  void shutdown() noexcept;
 private:
  struct State; struct Registry;
  static Registry& registry(); static void complete(ModContext*, HttpRequestHandle, const HttpResponseView*, void*) noexcept;
  void cancel() noexcept;
  LoginTransportSink& sink_; ModContext* context_; const HttpService& http_; std::shared_ptr<State> state_;
};
}
