#include "award_scheduler.hpp"

#include <algorithm>
#include <limits>
#include <thread>

namespace dusk::ra::core {
namespace {
constexpr std::uint64_t kSeconds = 1000;
}

AwardScheduler::AwardScheduler(ModContext* context, const HttpService& http,
                               IntentStore& store,
                               std::uint64_t session_generation) noexcept
    : store_(store), creator_thread_(std::this_thread::get_id()),
      session_generation_(session_generation),
      transport_(*this, context, http) {
  if (context == nullptr || session_generation == 0 || !transport_.ready()) valid_ = false;
}

AwardScheduler::~AwardScheduler() {
  invalidate();
  transport_.shutdown();
}

bool AwardScheduler::creator_thread() const noexcept {
  return std::this_thread::get_id() == creator_thread_;
}

void AwardScheduler::post_award_completion(AwardTransportCompletion value) noexcept {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!valid_ || completion_.present) return;
  completion_.value = value;
  completion_.present = true;
}

AwardSchedulerResult AwardScheduler::schedule_next(protocol::AccountView account,
                                                   std::uint64_t now) noexcept {
  try {
    if (!creator_thread() || !valid_ || blocked_) return AwardSchedulerResult::InvalidState;
    if (account.username.empty() || account.api_token.empty() || in_flight_) {
      return in_flight_ ? AwardSchedulerResult::Deferred : AwardSchedulerResult::InvalidState;
    }
    IntentStoreView view{};
    if (store_.view(&view) != IntentStoreResult::Ok || view.intents == nullptr)
      return AwardSchedulerResult::InvalidState;
    if (attempted_.capacity() < IntentStore::kMaxIntents)
      attempted_.reserve(IntentStore::kMaxIntents);
    bool future_intent = false;
    for (const DurableIntent& intent : *view.intents) {
      if (intent.state != DurableIntentState::Queued ||
          std::find(attempted_.begin(), attempted_.end(), intent.achievement_id) !=
              attempted_.end()) continue;
      if (now < intent.fact_time_unix_ms) {
        future_intent = true;
        continue;
      }
      const std::uint64_t elapsed = (now - intent.fact_time_unix_ms) / kSeconds;
      const auto seconds = elapsed > std::numeric_limits<std::uint32_t>::max()
                               ? std::numeric_limits<std::uint32_t>::max()
                               : static_cast<std::uint32_t>(elapsed);
      protocol::OwnedRequest request;
      if (protocol::build_award_request(
              {{account.username, account.api_token},
               {protocol::kAwardGameId, protocol::kAwardGameHash},
               intent.achievement_id, seconds},
              request) != protocol::ProtocolResult::Ok) {
        attempted_.push_back(intent.achievement_id);
        return AwardSchedulerResult::InvalidState;
      }
      attempted_.push_back(intent.achievement_id);
      if (!transport_.submit({session_generation_, intent.achievement_id, seconds,
                              std::move(request)})) {
        return AwardSchedulerResult::Deferred;
      }
      in_flight_ = true;
      in_flight_achievement_ = intent.achievement_id;
      in_flight_sequence_ = intent.sequence;
      return AwardSchedulerResult::Submitted;
    }
    return future_intent ? AwardSchedulerResult::Deferred
                         : AwardSchedulerResult::NoWork;
  } catch (...) {
    return AwardSchedulerResult::InvalidState;
  }
}

AwardSchedulerResult AwardScheduler::pump() noexcept {
  if (!creator_thread() || !valid_ || blocked_) return AwardSchedulerResult::InvalidState;
  Completion received;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!completion_.present) return in_flight_ ? AwardSchedulerResult::Deferred
                                                : AwardSchedulerResult::NoWork;
    received = completion_;
    completion_.present = false;
  }
  const std::uint32_t achievement_id = in_flight_achievement_;
  const std::uint64_t sequence = in_flight_sequence_;
  in_flight_ = false;
  in_flight_achievement_ = 0;
  in_flight_sequence_ = 0;
  const auto& value = received.value;
  if (value.generation != session_generation_ ||
      value.achievement_id != achievement_id || value.achievement_id == 0) {
    blocked_ = true;
    return AwardSchedulerResult::Blocked;
  }
  if (value.outcome != AwardTransportOutcome::Response)
    return AwardSchedulerResult::Deferred;
  if (value.response.result == protocol::AwardResult::Awarded ||
      value.response.result == protocol::AwardResult::AlreadyAwarded) {
    const IntentStoreResult result =
        store_.confirm_durable(achievement_id, sequence);
    if (result != IntentStoreResult::Ok) {
      blocked_ = true;
      return AwardSchedulerResult::Blocked;
    }
    return AwardSchedulerResult::Confirmed;
  }
  if (value.response.result == protocol::AwardResult::PermanentFailure) {
    blocked_ = true;
    return AwardSchedulerResult::PermanentFailure;
  }
  return AwardSchedulerResult::Deferred;
}

void AwardScheduler::invalidate() noexcept {
  if (!creator_thread()) return;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    valid_ = false;
    completion_ = {};
  }
  transport_.invalidate();
  in_flight_ = false;
  in_flight_achievement_ = 0;
  in_flight_sequence_ = 0;
  attempted_.clear();
}
}  // namespace dusk::ra::core
