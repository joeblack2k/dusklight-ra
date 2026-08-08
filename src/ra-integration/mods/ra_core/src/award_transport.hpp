#pragma once

#include "protocol/award_protocol.hpp"
#include "mods/svc/http.h"

#include <cstdint>
#include <memory>

namespace dusk::ra::core {

enum class AwardTransportOutcome { NotSent, Response, Ambiguous };

struct AwardTransportCompletion {
  std::uint64_t generation = 0;
  std::uint32_t achievement_id = 0;
  AwardTransportOutcome outcome = AwardTransportOutcome::Ambiguous;
  protocol::AwardResponse response{};
};

// The sink must outlive this bridge and must not reenter it from this callback.
class AwardTransportSink {
 public:
  virtual ~AwardTransportSink() = default;
  virtual void post_award_completion(AwardTransportCompletion completion) noexcept = 0;
};

struct AwardTransportEpoch {
  std::uint64_t generation = 0;
  std::uint32_t achievement_id = 0;
  std::uint32_t seconds_since_unlock = 0;
  protocol::OwnedRequest request;
};

class AwardTransport {
 public:
  static constexpr std::uint32_t kTimeoutMs = 15000;
  AwardTransport(AwardTransportSink& sink, ModContext* context,
                 const HttpService& http) noexcept;
  ~AwardTransport();
  AwardTransport(const AwardTransport&) = delete;
  AwardTransport& operator=(const AwardTransport&) = delete;

  bool submit(AwardTransportEpoch epoch) noexcept;
  bool ready() const noexcept { return static_cast<bool>(dispatch_); }
  void invalidate() noexcept;
  void shutdown() noexcept;

 private:
  struct DispatchState;
  struct DispatchRegistry;
  static DispatchRegistry& registry();
  static void on_http_completion(ModContext*, HttpRequestHandle,
                                 const HttpResponseView*, void*) noexcept;
  void cancel_current() noexcept;

  AwardTransportSink& sink_;
  ModContext* const context_;
  const HttpService& http_;
  std::shared_ptr<DispatchState> dispatch_;
};

}  // namespace dusk::ra::core
