#include "session_core.hpp"

#include <limits>
#include <utility>

namespace dusk::ra::core {
namespace {

constexpr const char* kCatalogUnavailable = "catalog unavailable";

}  // namespace

bool SessionCore::activate_offline_catalog() {
  if (!on_creator_thread()) return false;
  std::lock_guard<std::mutex> lock(mutex_);
  if (state_ != SessionState::FetchingCatalog) return false;
  clear_session_data();
  block_reason_ = "";
  state_ = SessionState::OfflineActive;
  return true;
}

bool SessionCore::block_catalog() {
  if (!on_creator_thread()) return false;
  std::lock_guard<std::mutex> lock(mutex_);
  if (state_ != SessionState::FetchingCatalog) return false;
  clear_session_data();
  block_reason_ = kCatalogUnavailable;
  state_ = SessionState::Blocked;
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

}  // namespace dusk::ra::core
