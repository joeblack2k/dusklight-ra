#include "definition_identity.hpp"

#include "sha256.hpp"

extern "C" {
#include "rhash/md5.h"
}

#include <limits>

namespace dusk::ra::core {

std::array<std::uint8_t, 32> definition_identity(std::string_view definition) noexcept {
  if (definition.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    return {};
  md5_state_t state;
  md5_byte_t digest[16];
  md5_init(&state);
  md5_append(&state, reinterpret_cast<const md5_byte_t*>(definition.data()),
             static_cast<int>(definition.size()));
  md5_finish(&state, digest);
  static constexpr char kHex[] = "0123456789abcdef";
  char encoded[32];
  for (std::size_t index = 0; index < sizeof(digest); ++index) {
    encoded[index * 2] = kHex[digest[index] >> 4];
    encoded[index * 2 + 1] = kHex[digest[index] & 0x0f];
  }
  return sha256(encoded, sizeof(encoded));
}

}  // namespace dusk::ra::core
