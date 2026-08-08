#pragma once

#include "mods/svc/persistent_storage.h"

#include <array>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace dusk::ra::core {

enum class CatalogStateResult {
  Ok,
  NotFound,
  InvalidArgument,
  TooLarge,
  QuotaExceeded,
  Corrupt,
  IoError,
  Unavailable,
};

enum class CatalogSetType : std::uint8_t {
  Core = 0,
  Bonus = 1,
  Specialty = 2,
  Exclusive = 3,
};

enum class CatalogAchievementCategory : std::uint8_t {
  Core = 0,
  Unofficial = 1,
};

enum class CatalogAchievementType : std::uint8_t {
  Standard = 0,
  Missable = 1,
  Progression = 2,
  Win = 3,
};

struct CatalogAchievement {
  std::uint32_t id = 0;
  std::uint32_t points = 0;
  CatalogAchievementCategory category = CatalogAchievementCategory::Core;
  CatalogAchievementType type = CatalogAchievementType::Standard;
  std::int64_t server_updated = 0;
  std::array<std::uint8_t, 32> definition_digest{};
  std::string title;
  std::string description;
  std::string definition;
  std::string badge_name;
  std::string badge_url;
  std::string badge_locked_url;
};

struct CatalogLeaderboard {
  std::uint32_t id = 0;
  std::int32_t format = 0;
  bool lower_is_better = false;
  bool hidden = false;
  std::string title;
  std::string description;
  std::string definition;
};

struct CatalogSet {
  std::uint32_t id = 0;
  std::uint32_t game_id = 0;
  CatalogSetType type = CatalogSetType::Core;
  std::string title;
  std::string image_name;
  std::string image_url;
  std::vector<CatalogAchievement> achievements;
  std::vector<CatalogLeaderboard> leaderboards;
};

struct CatalogSnapshot {
  std::uint32_t game_id = 0;
  std::uint32_t console_id = 0;
  std::uint32_t session_game_id = 0;
  std::string title;
  std::string image_name;
  std::string image_url;
  std::string rich_presence;
  std::vector<CatalogSet> sets;
};

struct CatalogView {
  const CatalogSnapshot* snapshot = nullptr;
  const CatalogSet* active_core = nullptr;
};

class CatalogState {
 public:
  static constexpr const char* kPath = "catalog/game-3934.v1";

  CatalogState(ModContext* context, const PersistentStorageService* storage) noexcept;
  ~CatalogState();

  CatalogState(const CatalogState&) = delete;
  CatalogState& operator=(const CatalogState&) = delete;

  CatalogStateResult load() noexcept;
  CatalogStateResult store(const CatalogSnapshot& candidate) noexcept;
  CatalogStateResult view(CatalogView* out) const noexcept;
  CatalogStateResult remove() noexcept;
  CatalogStateResult shutdown() noexcept;
  static CatalogStateResult validate(const CatalogSnapshot& candidate) noexcept;

 private:
  CatalogStateResult load_impl();
  CatalogStateResult store_impl(const CatalogSnapshot& candidate);
  bool on_creator_thread() const noexcept;
  bool valid_storage() const noexcept;
  void clear_current() noexcept;

  const std::thread::id creator_thread_;
  ModContext* const context_;
  const PersistentStorageService* const storage_;
  CatalogSnapshot current_;
  bool has_current_ = false;
  bool accepting_ = true;
};

}  // namespace dusk::ra::core
