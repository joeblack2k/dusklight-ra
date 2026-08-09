#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace dusk::ra::core {

std::array<std::uint8_t, 32> definition_identity(std::string_view definition) noexcept;

}  // namespace dusk::ra::core
