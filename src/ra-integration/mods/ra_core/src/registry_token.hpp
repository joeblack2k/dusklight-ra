#pragma once

#include <cstdint>
#include <limits>

namespace dusk::ra::core {

inline std::uintptr_t take_registry_token(std::uintptr_t& next_token) noexcept {
  if (next_token == 0) return 0;
  const std::uintptr_t token = next_token;
  next_token = token == std::numeric_limits<std::uintptr_t>::max() ? 0 : token + 1;
  return token;
}

}  // namespace dusk::ra::core
