#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace dusk::ra::core {

std::array<std::uint8_t, 32> sha256(const void* data, std::size_t size) noexcept;
std::string sha256_hex(const void* data, std::size_t size);

}  // namespace dusk::ra::core
