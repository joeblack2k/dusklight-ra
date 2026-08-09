#include "ping_scheduler.hpp"

namespace dusk::ra::core {

PingScheduler::PingScheduler(ModContext* context, const HttpService& http,
                             std::uint64_t session_generation) noexcept
    : transport_(*this, context, http),
      creator_thread_(std::this_thread::get_id()),
      session_generation_(session_generation) {
  valid_ = context != nullptr && session_generation != 0 && transport_.ready();
}

PingScheduler::~PingScheduler() {
  // Transport shutdown is the callback barrier and must come before mutex_:
  // completion callbacks acquire the transport lock before this scheduler lock.
  transport_.shutdown();
  {
    std::lock_guard lock(mutex_);
    valid_ = false;
    completion_ = {};
  }
}

bool PingScheduler::creator_thread() const noexcept {
  return std::this_thread::get_id() == creator_thread_;
}

bool PingScheduler::valid() noexcept {
  std::lock_guard lock(mutex_);
  return valid_;
}

void PingScheduler::post_ping_completion(
    PingTransportCompletion completion) noexcept {
  std::lock_guard lock(mutex_);
  if (!valid_ || completion_.present) return;
  completion_.value = completion;
  completion_.present = true;
}

void PingScheduler::suspend() noexcept {
  if (in_flight_) transport_.invalidate();
  in_flight_ = false;
}

PingSchedulerResult PingScheduler::pump(
    PingSessionState state, std::uint64_t now,
    std::uint64_t frames_processed, protocol::AccountView account) noexcept {
  if (!creator_thread() || !valid()) return PingSchedulerResult::InvalidState;
  if (blocked_) return PingSchedulerResult::Blocked;

  Completion received;
  {
    std::lock_guard lock(mutex_);
    if (completion_.present) {
      received = completion_;
      completion_.present = false;
    }
  }
  if (received.present) {
    in_flight_ = false;
    const auto& completion = received.value;
    last_completion_ = completion;
    if (completion.generation != session_generation_) {
      blocked_ = true;
      return PingSchedulerResult::Blocked;
    }
    if (completion.outcome == PingTransportOutcome::Response) {
      switch (completion.response.result) {
        case protocol::PingResult::Accepted:
        case protocol::PingResult::Transient:
          break;
        case protocol::PingResult::Rejected:
        case protocol::PingResult::PermanentFailure:
        case protocol::PingResult::InvalidResponse:
          blocked_ = true;
          return PingSchedulerResult::Blocked;
      }
    }
  }

  if (state != PingSessionState::Active) {
    if (started_) {
      if (frames_processed < last_seen_frame_) {
        blocked_ = true;
        return PingSchedulerResult::Blocked;
      }
      last_seen_frame_ = frames_processed;
      if (frames_processed > last_attempt_frame_)
        last_attempt_frame_ = frames_processed;
    }
    suspend();
    return started_ ? PingSchedulerResult::Waiting
                    : PingSchedulerResult::NoWork;
  }

  if (!started_) {
    started_ = true;
    deadline_ms_ = now + kInitialDelayMs;
    last_seen_frame_ = frames_processed;
    last_attempt_frame_ = frames_processed;
    return PingSchedulerResult::Waiting;
  }

  if (frames_processed < last_seen_frame_) {
    blocked_ = true;
    return PingSchedulerResult::Blocked;
  }
  last_seen_frame_ = frames_processed;

  if (in_flight_ || now < deadline_ms_ ||
      frames_processed <= last_attempt_frame_)
    return PingSchedulerResult::Waiting;

  protocol::OwnedRequest request;
  if (protocol::build_ping_request(
          {account,
           {protocol::kPingGameId, protocol::kPingGameHash},
           {},
           false},
          request) != protocol::ProtocolResult::Ok) {
    blocked_ = true;
    return PingSchedulerResult::Blocked;
  }

  last_attempt_frame_ = frames_processed;
  deadline_ms_ = now + kIntervalMs;
  if (!transport_.submit({session_generation_, std::move(request)}))
    return PingSchedulerResult::Waiting;
  in_flight_ = true;
  return PingSchedulerResult::Submitted;
}

bool PingScheduler::take_completion(PingTransportCompletion* out) noexcept {
  if (!creator_thread() || !out || !last_completion_) return false;
  *out = *last_completion_;
  last_completion_.reset();
  return true;
}

void PingScheduler::invalidate() noexcept {
  if (!creator_thread()) return;
  {
    std::lock_guard lock(mutex_);
    valid_ = false;
    completion_ = {};
  }
  last_completion_.reset();
  transport_.invalidate();
  in_flight_ = false;
}

}  // namespace dusk::ra::core
