#pragma once

#include "protocol/rcheevos_protocol.hpp"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace dusk::ra::core {

enum class SessionState {
  Disabled,
  WaitingForDisc,
  HashingDisc,
  UnsupportedDisc,
  NeedsAuthentication,
  Authenticating,
  FetchingCatalog,
  StartingSession,
  Active,
  OfflineActive,
  Blocked,
  ShuttingDown,
};

struct SessionSnapshot {
  SessionState state = SessionState::Disabled;
  std::uint64_t generation = 0;
  std::vector<std::uint32_t> remote_unlocks;
  const char* block_reason = "";
};

struct StartSessionEpoch {
  std::uint64_t generation = 0;
  protocol::OwnedRequest request;
  StartSessionEpoch() = default;
  StartSessionEpoch(std::uint64_t generation_value, protocol::OwnedRequest request_value)
      : generation(generation_value), request(std::move(request_value)) {}
  StartSessionEpoch(StartSessionEpoch&&) noexcept = default;
  StartSessionEpoch& operator=(StartSessionEpoch&&) noexcept = default;
  StartSessionEpoch(const StartSessionEpoch&) = delete;
  StartSessionEpoch& operator=(const StartSessionEpoch&) = delete;
};

class SessionCore {
 public:
  SessionCore();

  SessionSnapshot snapshot() const;
  bool enable();
  bool accept_forced_game();
  bool begin_hashing_disc();
  bool reject_disc();
  bool require_authentication();
  bool block_hashing_disc();
  bool catalog_available();
  bool begin_authentication();
  bool authentication_rejected();
  bool authentication_accepted();
  bool activate_offline_catalog();
  bool block_catalog();
  std::optional<StartSessionEpoch> begin_start_session(protocol::AccountView account,
                                                        protocol::GameView game);
  void post_start_session_completion(std::uint64_t generation, int http_status,
                                     std::string_view body);
  bool pump();
  bool invalidate();
  bool shutdown();

 private:
  struct Completion {
    std::uint64_t generation = 0;
    int http_status = 0;
    std::string body;
    bool oversized = false;
  };

  bool on_creator_thread() const noexcept;
  bool transition(SessionState expected, SessionState next);
  bool next_generation_or_block();
  void clear_session_data();

  const std::thread::id creator_thread_;
  mutable std::mutex mutex_;
  SessionState state_ = SessionState::Disabled;
  std::uint64_t generation_ = 0;
  std::vector<std::uint32_t> remote_unlocks_;
  const char* block_reason_ = "";
  std::optional<Completion> completion_;
  bool completion_seen_ = false;
};

}  // namespace dusk::ra::core
