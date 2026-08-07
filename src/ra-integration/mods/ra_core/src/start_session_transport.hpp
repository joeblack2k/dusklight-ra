#pragma once

#include "session_core.hpp"
#include "mods/svc/http.h"

#include <cstdint>
#include <memory>

namespace dusk::ra::core {

class StartSessionTransport {
 public:
  static constexpr std::uint32_t kTimeoutMs = 15000;

  StartSessionTransport(SessionCore& core, ModContext* context, const HttpService& http) noexcept;
  ~StartSessionTransport();

  StartSessionTransport(const StartSessionTransport&) = delete;
  StartSessionTransport& operator=(const StartSessionTransport&) = delete;

  bool submit(StartSessionEpoch epoch) noexcept;
  void invalidate() noexcept;
  void shutdown() noexcept;

 private:
  friend struct StartSessionTransportTestAccess;

  struct DispatchState;
  struct DispatchRegistry;

  static void on_http_completion(ModContext* context, HttpRequestHandle handle,
                                 const HttpResponseView* response, void* user_data) noexcept;
  static void exhaust_registry_for_test() noexcept;
  static DispatchRegistry& registry();
  void cancel_current() noexcept;

  SessionCore& core_;
  ModContext* const context_;
  const HttpService& http_;
  std::shared_ptr<DispatchState> dispatch_;
};

}  // namespace dusk::ra::core
