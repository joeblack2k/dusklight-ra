#pragma once

#include <cstddef>
#include <string_view>

namespace dusk::ra::core::protocol {

inline constexpr std::size_t kMaxCatalogResponseBytes = 1024U * 1024U;

bool valid_raw_catalog_enums(std::string_view json) noexcept;

}  // namespace dusk::ra::core::protocol
