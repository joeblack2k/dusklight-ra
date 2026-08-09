#pragma once
#include "ping_transport.hpp"
#include <cstdint>
#include <mutex>
#include <optional>
#include <thread>

namespace dusk::ra::core {

enum class PingSessionState { Inactive, Active, Paused };
enum class PingSchedulerResult { Submitted, Waiting, Blocked, InvalidState, NoWork };

// Creator-thread API. The frame counter must come from the game runtime and be
// monotonic for the lifetime of the supplied session generation.
class PingScheduler final : public PingTransportSink {
 public:
  static constexpr std::uint64_t kInitialDelayMs = 30000;
  static constexpr std::uint64_t kIntervalMs = 120000;

  PingScheduler(ModContext*, const HttpService&,
                std::uint64_t session_generation) noexcept;
  ~PingScheduler() override;
  PingScheduler(const PingScheduler&) = delete;
  PingScheduler& operator=(const PingScheduler&) = delete;

  PingSchedulerResult pump(PingSessionState, std::uint64_t monotonic_ms,
                           std::uint64_t frames_processed,
                           protocol::AccountView) noexcept;
  bool take_completion(PingTransportCompletion* out) noexcept;
  void invalidate() noexcept;
  void post_ping_completion(PingTransportCompletion) noexcept override;

 private:
  struct Completion {
    PingTransportCompletion value;
    bool present = false;
  };

  bool creator_thread() const noexcept;
  bool valid() noexcept;
  void suspend() noexcept;

  PingTransport transport_;
  const std::thread::id creator_thread_;
  const std::uint64_t session_generation_;
  std::uint64_t deadline_ms_ = 0;
  std::uint64_t last_seen_frame_ = 0;
  std::uint64_t last_attempt_frame_ = 0;
  bool started_ = false;
  bool in_flight_ = false;
  bool blocked_ = false;
  std::mutex mutex_;
  bool valid_ = true;
  Completion completion_{};
  std::optional<PingTransportCompletion> last_completion_;
};

}  // namespace dusk::ra::core
