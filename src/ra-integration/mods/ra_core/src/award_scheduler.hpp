#pragma once

#include "award_transport.hpp"
#include "intent_store.hpp"

#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

namespace dusk::ra::core {

enum class AwardSchedulerResult {
  Confirmed,
  Deferred,
  PermanentFailure,
  Blocked,
  InvalidState,
  Submitted,
  NoWork,
};

// Creator-thread API. IntentStore must already be loaded and reconciled for this
// exact fresh Active session; this class performs no mapping query or reconcile.
class AwardScheduler final : public AwardTransportSink {
 public:
  AwardScheduler(ModContext*, const HttpService&, IntentStore&, std::uint64_t session_generation) noexcept;
  ~AwardScheduler() override;
  AwardScheduler(const AwardScheduler&) = delete;
  AwardScheduler& operator=(const AwardScheduler&) = delete;

  AwardSchedulerResult schedule_next(protocol::AccountView account,
                                      std::uint64_t now_unix_ms) noexcept;
  AwardSchedulerResult pump() noexcept;
  void invalidate() noexcept;
  void post_award_completion(AwardTransportCompletion) noexcept override;

 private:
  struct Completion {
    AwardTransportCompletion value;
    bool present = false;
  };
  bool creator_thread() const noexcept;
  IntentStore& store_;
  const std::thread::id creator_thread_;
  const std::uint64_t session_generation_;
  AwardTransport transport_;
  std::vector<std::uint32_t> attempted_;
  std::mutex mutex_;
  Completion completion_{};
  bool in_flight_ = false;
  std::uint32_t in_flight_achievement_ = 0;
  std::uint64_t in_flight_sequence_ = 0;
  bool blocked_ = false;
  bool valid_ = true;
};

}  // namespace dusk::ra::core
