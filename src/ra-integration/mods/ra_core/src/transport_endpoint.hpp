#pragma once

#include <string_view>

namespace dusk::ra::core::protocol {

inline std::string_view g_transport_endpoint = "https://retroachievements.org/dorequest.php";

inline void set_transport_endpoint_for_test(std::string_view endpoint) noexcept {
  g_transport_endpoint = endpoint;
}

inline std::string_view transport_endpoint() noexcept { return g_transport_endpoint; }

}  // namespace dusk::ra::core::protocol
