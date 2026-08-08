#pragma once
#include "protocol/rcheevos_protocol.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace dusk::ra::core::protocol {

inline constexpr std::uint32_t kPingGameId = 3934;
inline constexpr std::string_view kPingGameHash =
    "0d02d0c796d09d6df9109ffba0dca877";
inline constexpr std::size_t kMaxPingRequestBytes = 4096;
inline constexpr std::size_t kMaxPingResponseBytes = 64U * 1024U;

struct PingRequestInput {
  AccountView account;
  GameView game;
  std::string_view rich_presence;
  bool hardcore = false;
};

enum class PingResult {
  Accepted,
  Transient,
  Rejected,
  PermanentFailure,
  InvalidResponse,
};

struct PingResponse {
  PingResult result = PingResult::InvalidResponse;
};

ProtocolResult build_ping_request(PingRequestInput input,
                                  OwnedRequest& request) noexcept;
bool valid_ping_post_data(std::string_view) noexcept;
PingResult parse_ping_response(int http_status, std::string_view body,
                               PingResponse& output) noexcept;

}  // namespace dusk::ra::core::protocol
