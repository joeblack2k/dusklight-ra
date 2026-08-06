#pragma once

#include <cstddef>
#include <cstdint>

namespace dusk::ra::disc {

struct LogicalDiscView {
  void* context;
  std::uint64_t logical_size;
  bool (*read_at)(void* context, std::uint64_t offset, std::uint8_t* out, std::size_t bytes);
};

bool hash_gamecube(const LogicalDiscView& disc, char out_hash[33]);

}  // namespace dusk::ra::disc
