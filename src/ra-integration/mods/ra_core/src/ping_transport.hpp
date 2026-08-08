#pragma once
#include "protocol/ping_protocol.hpp"
#include "mods/svc/http.h"
#include <cstdint>
#include <memory>

namespace dusk::ra::core {

enum class PingTransportOutcome { Response, NotSent, Ambiguous };

struct PingTransportCompletion {
  std::uint64_t generation = 0;
  PingTransportOutcome outcome = PingTransportOutcome::Ambiguous;
  protocol::PingResponse response{};
};

// The sink must outlive this bridge and must not reenter it from this callback.
class PingTransportSink {
 public:
  virtual ~PingTransportSink() = default;
  virtual void post_ping_completion(PingTransportCompletion) noexcept = 0;
};

struct PingTransportEpoch {
  std::uint64_t generation = 0;
  protocol::OwnedRequest request;
};

class PingTransport {
 public:
  static constexpr std::uint32_t kTimeoutMs = 15000;

  PingTransport(PingTransportSink&, ModContext*, const HttpService&) noexcept;
  ~PingTransport();
  PingTransport(const PingTransport&) = delete;
  PingTransport& operator=(const PingTransport&) = delete;

  bool ready() const noexcept;
  bool submit(PingTransportEpoch) noexcept;
  void invalidate() noexcept;
  void shutdown() noexcept;

 private:
  struct DispatchState;
  struct DispatchRegistry;
  static DispatchRegistry& registry();
  static void on_http_completion(ModContext*, HttpRequestHandle,
                                 const HttpResponseView*, void*) noexcept;
  void cancel_current() noexcept;

  PingTransportSink& sink_;
  ModContext* const context_;
  const HttpService& http_;
  std::shared_ptr<DispatchState> dispatch_;
};

}  // namespace dusk::ra::core
