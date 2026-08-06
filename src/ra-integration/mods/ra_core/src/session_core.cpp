#include "session_core.hpp"

#include <limits>
#include <utility>

namespace dusk::ra::core {
namespace {

constexpr const char* kResponseTooLarge = "start-session response too large";
constexpr const char* kResponseInvalid = "start-session response invalid";
constexpr const char* kGenerationExhausted = "session generation exhausted";

}  // namespace

SessionCore::SessionCore() : creator_thread_(std::this_thread::get_id()) {}

SessionSnapshot SessionCore::snapshot() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return {state_, generation_, remote_unlocks_, block_reason_};
}

bool SessionCore::on_creator_thread() const noexcept {
  return std::this_thread::get_id() == creator_thread_;
}

bool SessionCore::transition(SessionState expected, SessionState next) {
  if (!on_creator_thread()) return false;
  std::lock_guard<std::mutex> lock(mutex_);
  if (state_ != expected) return false;
  state_ = next;
  return true;
}

bool SessionCore::enable() {
  return transition(SessionState::Disabled, SessionState::WaitingForDisc);
}

bool SessionCore::begin_hashing_disc() {
  return transition(SessionState::WaitingForDisc, SessionState::HashingDisc);
}

bool SessionCore::reject_disc() {
  return transition(SessionState::HashingDisc, SessionState::UnsupportedDisc);
}

bool SessionCore::require_authentication() {
  return transition(SessionState::HashingDisc, SessionState::NeedsAuthentication);
}

bool SessionCore::catalog_available() {
  return transition(SessionState::HashingDisc, SessionState::FetchingCatalog);
}

bool SessionCore::begin_authentication() {
  return transition(SessionState::NeedsAuthentication, SessionState::Authenticating);
}

bool SessionCore::authentication_rejected() {
  return transition(SessionState::Authenticating, SessionState::NeedsAuthentication);
}

bool SessionCore::authentication_accepted() {
  return transition(SessionState::Authenticating, SessionState::FetchingCatalog);
}

bool SessionCore::next_generation_or_block() {
  if (generation_ == std::numeric_limits<std::uint64_t>::max()) {
    if (state_ == SessionState::Blocked && block_reason_ == kGenerationExhausted)
      return false;
    clear_session_data();
    state_ = SessionState::Blocked;
    block_reason_ = kGenerationExhausted;
    return false;
  }
  ++generation_;
  return true;
}

std::optional<StartSessionEpoch> SessionCore::begin_start_session(protocol::AccountView account,
                                                                   protocol::GameView game) {
  if (!on_creator_thread()) return std::nullopt;
  std::lock_guard<std::mutex> lock(mutex_);
  if (state_ != SessionState::FetchingCatalog) return std::nullopt;
  if (generation_ == std::numeric_limits<std::uint64_t>::max()) {
    next_generation_or_block();
    return std::nullopt;
  }

  protocol::OwnedRequest request;
  if (protocol::build_start_session_request(account, game, request) != protocol::ProtocolResult::Ok)
    return std::nullopt;

  ++generation_;
  completion_.reset();
  completion_seen_ = false;
  state_ = SessionState::StartingSession;
  return StartSessionEpoch{generation_, std::move(request)};
}

void SessionCore::post_start_session_completion(std::uint64_t generation, int http_status,
                                                std::string_view body) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (state_ != SessionState::StartingSession || generation != generation_ || completion_seen_)
    return;

  completion_seen_ = true;
  if (body.size() > protocol::kMaxStartSessionResponseBytes) {
    completion_ = Completion{generation, http_status, {}, true};
    return;
  }
  try {
    completion_ = Completion{generation, http_status, std::string(body), false};
  } catch (...) {
    completion_ = Completion{generation, http_status, {}, true};
  }
}

bool SessionCore::pump() {
  if (!on_creator_thread()) return false;

  Completion completion;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!completion_ || completion_->generation != generation_ ||
        state_ != SessionState::StartingSession)
      return false;
    completion = std::move(*completion_);
    completion_.reset();
  }

  protocol::StartSessionData data;
  const protocol::ProtocolResult result =
      completion.oversized
          ? protocol::ProtocolResult::InvalidResponse
          : protocol::parse_start_session_response(completion.http_status, completion.body, data);

  std::lock_guard<std::mutex> lock(mutex_);
  if (state_ != SessionState::StartingSession || completion.generation != generation_)
    return false;
  if (result != protocol::ProtocolResult::Ok) {
    clear_session_data();
    state_ = SessionState::Blocked;
    block_reason_ = completion.oversized ? kResponseTooLarge : kResponseInvalid;
    return true;
  }

  remote_unlocks_ = std::move(data.remote_unlocks);
  block_reason_ = "";
  state_ = SessionState::Active;
  return true;
}

void SessionCore::clear_session_data() {
  completion_.reset();
  completion_seen_ = false;
  remote_unlocks_.clear();
}

bool SessionCore::invalidate() {
  if (!on_creator_thread()) return false;
  std::lock_guard<std::mutex> lock(mutex_);
  if (state_ == SessionState::ShuttingDown) return false;
  if (!next_generation_or_block()) return false;
  clear_session_data();
  block_reason_ = "";
  state_ = SessionState::WaitingForDisc;
  return true;
}

bool SessionCore::shutdown() {
  if (!on_creator_thread()) return false;
  std::lock_guard<std::mutex> lock(mutex_);
  if (state_ == SessionState::ShuttingDown) return false;
  if (!next_generation_or_block()) return false;
  clear_session_data();
  block_reason_ = "";
  state_ = SessionState::ShuttingDown;
  return true;
}

}  // namespace dusk::ra::core
