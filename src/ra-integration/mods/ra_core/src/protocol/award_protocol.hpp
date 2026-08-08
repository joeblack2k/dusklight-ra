#pragma once

#include "protocol/rcheevos_protocol.hpp"

#include <cstdint>
#include <string_view>

namespace dusk::ra::core::protocol {

struct AwardRequestInput {
  AccountView account;
  GameView game;
  std::uint32_t achievement_id = 0;
  std::uint32_t seconds_since_unlock = 0;
};

enum class AwardResult { Awarded, AlreadyAwarded, Transient, PermanentFailure,
                         InvalidResponse };

struct AwardResponse {
  AwardResult result = AwardResult::InvalidResponse;
  std::uint32_t new_player_score = 0;
  std::uint32_t new_player_score_softcore = 0;
  std::uint32_t achievements_remaining = 0;
};

inline constexpr std::uint32_t kAwardGameId = 3934;
inline constexpr std::string_view kAwardGameHash =
    "0d02d0c796d09d6df9109ffba0dca877";
inline constexpr std::size_t kMaxAwardRequestBytes = 4096;
inline constexpr std::size_t kMaxAwardResponseBytes = 64U * 1024U;

ProtocolResult build_award_request(AwardRequestInput input,
                                    OwnedRequest& request) noexcept;
bool valid_award_post_data(std::string_view post_data,
                           std::uint32_t achievement_id,
                           std::uint32_t seconds_since_unlock) noexcept;
AwardResult parse_award_response(std::uint32_t expected_achievement_id,
                                 int http_status, std::string_view body,
                                 AwardResponse& output) noexcept;

}  // namespace dusk::ra::core::protocol
