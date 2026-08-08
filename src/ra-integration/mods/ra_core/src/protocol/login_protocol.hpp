#pragma once

#include "account_state.hpp"
#include "protocol/rcheevos_protocol.hpp"

#include <cstddef>
#include <string_view>

namespace dusk::ra::core::protocol {

inline constexpr std::size_t kMaxLoginResponseBytes = 64U * 1024U;

ProtocolResult build_login_request(std::string_view username, std::string_view password,
                                   OwnedRequest& request) noexcept;
bool valid_login_post_data(std::string_view post_data) noexcept;
ProtocolResult parse_login_response(int http_status, std::string_view body,
                                    AccountRecord& output) noexcept;

}  // namespace dusk::ra::core::protocol
