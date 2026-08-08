#pragma once

#include "catalog_state.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace dusk::ra::core {

struct MappingDefinition {
  std::uint32_t achievement_id = 0;
  std::array<std::uint8_t, 32> expected_digest{};
};

enum class MappingDefinitionStatus {
  Matched,
  Missing,
  Changed,
  DuplicateMapping,
  NonCore,
};

enum class MappingDefinitionGateResult {
  Ok,
  InvalidArgument,
  TooLarge,
  InvalidSnapshot,
  AllocationFailure,
};

MappingDefinitionGateResult gate_mapping_definitions(
    const CatalogSnapshot& snapshot, const std::vector<MappingDefinition>& mappings,
    std::vector<MappingDefinitionStatus>& statuses) noexcept;

}  // namespace dusk::ra::core
