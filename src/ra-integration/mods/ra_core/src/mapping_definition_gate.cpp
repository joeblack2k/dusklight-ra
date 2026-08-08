#include "mapping_definition_gate.hpp"
#include "sha256.hpp"

#include <algorithm>
#include <new>

namespace dusk::ra::core {
namespace {

constexpr std::size_t kMappingLimit = 4096;

}  // namespace

MappingDefinitionGateResult gate_mapping_definitions(
    const CatalogSnapshot& snapshot, const std::vector<MappingDefinition>& mappings,
    std::vector<MappingDefinitionStatus>& statuses) noexcept {
  statuses.clear();
  if (mappings.size() > kMappingLimit) return MappingDefinitionGateResult::TooLarge;
  const CatalogStateResult snapshot_result = CatalogState::validate(snapshot);
  if (snapshot_result == CatalogStateResult::IoError)
    return MappingDefinitionGateResult::AllocationFailure;
  if (snapshot_result != CatalogStateResult::Ok)
    return MappingDefinitionGateResult::InvalidSnapshot;
  try {
    for (const CatalogSet& set : snapshot.sets) {
      if (set.type != CatalogSetType::Core) continue;
      for (const CatalogAchievement& achievement : set.achievements) {
        if (sha256(achievement.definition.data(), achievement.definition.size()) !=
            achievement.definition_digest)
          return MappingDefinitionGateResult::InvalidSnapshot;
      }
    }
    for (const MappingDefinition& mapping : mappings)
      if (mapping.achievement_id == 0) return MappingDefinitionGateResult::InvalidArgument;

    std::vector<std::uint32_t> ids;
    ids.reserve(mappings.size());
    for (const MappingDefinition& mapping : mappings) ids.push_back(mapping.achievement_id);
    std::sort(ids.begin(), ids.end());

    std::vector<MappingDefinitionStatus> result;
    result.reserve(mappings.size());
    for (const MappingDefinition& mapping : mappings) {
      const auto range = std::equal_range(ids.begin(), ids.end(), mapping.achievement_id);
      if (range.second - range.first != 1) {
        result.push_back(MappingDefinitionStatus::DuplicateMapping);
        continue;
      }

      const CatalogAchievement* core_achievement = nullptr;
      bool outside_core = false;
      // ponytail: bounded 4096x4096 scan; add an ID index only if either limit grows.
      for (const CatalogSet& set : snapshot.sets) {
        for (const CatalogAchievement& achievement : set.achievements) {
          if (achievement.id != mapping.achievement_id) continue;
          if (set.type == CatalogSetType::Core) core_achievement = &achievement;
          else outside_core = true;
        }
      }
      if (!core_achievement) {
        result.push_back(outside_core ? MappingDefinitionStatus::NonCore
                                      : MappingDefinitionStatus::Missing);
      } else {
        const auto definition_digest =
            sha256(core_achievement->definition.data(), core_achievement->definition.size());
        result.push_back(definition_digest == mapping.expected_digest
                             ? MappingDefinitionStatus::Matched
                             : MappingDefinitionStatus::Changed);
      }
    }
    statuses.swap(result);
    return MappingDefinitionGateResult::Ok;
  } catch (const std::bad_alloc&) {
    statuses.clear();
    return MappingDefinitionGateResult::AllocationFailure;
  } catch (...) {
    statuses.clear();
    return MappingDefinitionGateResult::AllocationFailure;
  }
}

}  // namespace dusk::ra::core
