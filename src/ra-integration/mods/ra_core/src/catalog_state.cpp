#include "catalog_state.hpp"

#include <algorithm>
#include <cstring>
#include <new>
#include <utility>

namespace dusk::ra::core {
namespace {

constexpr std::array<std::uint8_t, 8> kMagic{{'D', 'U', 'S', 'K', 'C', 'A', 'T', '\0'}};
constexpr std::uint16_t kVersion = 1;
constexpr std::size_t kHeaderSize = 40;
constexpr std::size_t kSetFixedSize = 20;
constexpr std::size_t kAchievementFixedSize = 52;
constexpr std::size_t kLeaderboardFixedSize = 12;
constexpr std::uint32_t kGameId = 3934;
constexpr std::uint32_t kConsoleId = 16;
constexpr std::size_t kSetMax = 64;
constexpr std::size_t kAchievementMax = 4096;
constexpr std::size_t kLeaderboardMax = 1024;
constexpr std::size_t kTitleMax = 512;
constexpr std::size_t kDescriptionMax = 4096;
constexpr std::size_t kImageNameMax = 256;
constexpr std::size_t kUrlMax = 2048;
constexpr std::size_t kDefinitionMax = 64 * 1024;
constexpr std::size_t kRichPresenceMax = 256 * 1024;

enum class Validation {
  Valid,
  Invalid,
  TooLarge,
};

bool valid_utf8_no_nul(const std::string& value) noexcept {
  const auto* bytes = reinterpret_cast<const std::uint8_t*>(value.data());
  for (std::size_t index = 0; index < value.size();) {
    const std::uint8_t first = bytes[index];
    if (first == 0) return false;
    if (first <= 0x7f) {
      ++index;
      continue;
    }
    std::size_t continuation_count = 0;
    std::uint32_t code_point = 0;
    if (first >= 0xc2 && first <= 0xdf) {
      continuation_count = 1;
      code_point = first & 0x1f;
    } else if (first >= 0xe0 && first <= 0xef) {
      continuation_count = 2;
      code_point = first & 0x0f;
    } else if (first >= 0xf0 && first <= 0xf4) {
      continuation_count = 3;
      code_point = first & 0x07;
    } else {
      return false;
    }
    if (continuation_count > value.size() - index - 1) return false;
    for (std::size_t offset = 1; offset <= continuation_count; ++offset) {
      const std::uint8_t next = bytes[index + offset];
      if ((next & 0xc0) != 0x80) return false;
      code_point = (code_point << 6) | (next & 0x3f);
    }
    if ((continuation_count == 2 && code_point < 0x800) ||
        (continuation_count == 3 && code_point < 0x10000) ||
        (code_point >= 0xd800 && code_point <= 0xdfff) || code_point > 0x10ffff)
      return false;
    index += continuation_count + 1;
  }
  return true;
}

bool no_nul(const std::string& value) noexcept {
  return value.find('\0') == std::string::npos;
}

bool valid_url(const std::string& value) noexcept {
  return value.empty() || value.rfind("https://", 0) == 0;
}

bool valid_set_type(CatalogSetType type) noexcept {
  return type == CatalogSetType::Core || type == CatalogSetType::Bonus ||
         type == CatalogSetType::Specialty || type == CatalogSetType::Exclusive;
}

bool valid_category(CatalogAchievementCategory category) noexcept {
  return category == CatalogAchievementCategory::Core ||
         category == CatalogAchievementCategory::Unofficial;
}

bool valid_achievement_type(CatalogAchievementType type) noexcept {
  return type == CatalogAchievementType::Standard || type == CatalogAchievementType::Missable ||
         type == CatalogAchievementType::Progression || type == CatalogAchievementType::Win;
}

Validation text(const std::string& value, std::size_t maximum) noexcept {
  if (value.size() > maximum) return Validation::TooLarge;
  return valid_utf8_no_nul(value) ? Validation::Valid : Validation::Invalid;
}

Validation definition(const std::string& value) noexcept {
  if (value.size() > kDefinitionMax) return Validation::TooLarge;
  return !value.empty() && no_nul(value) ? Validation::Valid : Validation::Invalid;
}

Validation url(const std::string& value) noexcept {
  if (value.size() > kUrlMax) return Validation::TooLarge;
  if (!valid_utf8_no_nul(value) || !valid_url(value)) return Validation::Invalid;
  return Validation::Valid;
}

Validation merge(Validation left, Validation right) noexcept {
  if (left == Validation::TooLarge || right == Validation::TooLarge)
    return Validation::TooLarge;
  if (left == Validation::Invalid || right == Validation::Invalid) return Validation::Invalid;
  return Validation::Valid;
}

bool add_size(std::size_t& total, std::size_t increment) noexcept {
  if (increment > PERSISTENT_STORAGE_FILE_MAX_SIZE - total) return false;
  total += increment;
  return true;
}

bool add_lp_size(std::size_t& total, const std::string& value) noexcept {
  return add_size(total, 4) && add_size(total, value.size());
}

Validation validate_snapshot(const CatalogSnapshot& snapshot, bool require_canonical,
                             std::size_t* encoded_size) {
  if (snapshot.sets.size() > kSetMax) return Validation::TooLarge;
  if (snapshot.game_id != kGameId || snapshot.console_id != kConsoleId ||
      snapshot.session_game_id != kGameId)
    return Validation::Invalid;

  Validation result = Validation::Valid;
  result = merge(result, text(snapshot.title, kTitleMax));
  result = merge(result, text(snapshot.image_name, kImageNameMax));
  result = merge(result, url(snapshot.image_url));
  result = merge(result, text(snapshot.rich_presence, kRichPresenceMax));
  if (result != Validation::Valid) return result;

  std::size_t total = kHeaderSize;
  if (!add_lp_size(total, snapshot.title) || !add_lp_size(total, snapshot.image_name) ||
      !add_lp_size(total, snapshot.image_url) || !add_lp_size(total, snapshot.rich_presence))
    return Validation::TooLarge;

  std::size_t achievement_count = 0;
  std::size_t leaderboard_count = 0;
  std::size_t core_count = 0;
  std::vector<std::uint32_t> set_ids;
  std::vector<std::uint32_t> item_ids;
  set_ids.reserve(snapshot.sets.size());

  for (std::size_t set_index = 0; set_index < snapshot.sets.size(); ++set_index) {
    const CatalogSet& set = snapshot.sets[set_index];
    if (set.id == 0 || set.game_id != kGameId || !valid_set_type(set.type))
      return Validation::Invalid;
    if (set.type == CatalogSetType::Core) {
      ++core_count;
      if (set.achievements.empty()) return Validation::Invalid;
    }
    if (set.achievements.size() > kAchievementMax - achievement_count ||
        set.leaderboards.size() > kLeaderboardMax - leaderboard_count)
      return Validation::TooLarge;
    achievement_count += set.achievements.size();
    leaderboard_count += set.leaderboards.size();
    set_ids.push_back(set.id);

    result = merge(text(set.title, kTitleMax), text(set.image_name, kImageNameMax));
    result = merge(result, url(set.image_url));
    if (result != Validation::Valid) return result;
    if (!add_size(total, kSetFixedSize) || !add_lp_size(total, set.title) ||
        !add_lp_size(total, set.image_name) || !add_lp_size(total, set.image_url))
      return Validation::TooLarge;

    if (require_canonical && set_index != 0) {
      const CatalogSet& previous = snapshot.sets[set_index - 1];
      if (std::pair(previous.type, previous.id) >= std::pair(set.type, set.id))
        return Validation::Invalid;
    }

    for (std::size_t index = 0; index < set.achievements.size(); ++index) {
      const CatalogAchievement& achievement = set.achievements[index];
      if (achievement.id == 0 || !valid_category(achievement.category) ||
          !valid_achievement_type(achievement.type) || achievement.server_updated < 0)
        return Validation::Invalid;
      if (require_canonical && index != 0 &&
          set.achievements[index - 1].id >= achievement.id)
        return Validation::Invalid;
      item_ids.push_back(achievement.id);
      result = merge(text(achievement.title, kTitleMax),
                     text(achievement.description, kDescriptionMax));
      result = merge(result, definition(achievement.definition));
      result = merge(result, text(achievement.badge_name, kImageNameMax));
      result = merge(result, url(achievement.badge_url));
      result = merge(result, url(achievement.badge_locked_url));
      if (result != Validation::Valid) return result;
      if (!add_size(total, kAchievementFixedSize) ||
          !add_lp_size(total, achievement.title) ||
          !add_lp_size(total, achievement.description) ||
          !add_lp_size(total, achievement.definition) ||
          !add_lp_size(total, achievement.badge_name) ||
          !add_lp_size(total, achievement.badge_url) ||
          !add_lp_size(total, achievement.badge_locked_url))
        return Validation::TooLarge;
    }

    for (std::size_t index = 0; index < set.leaderboards.size(); ++index) {
      const CatalogLeaderboard& leaderboard = set.leaderboards[index];
      if (leaderboard.id == 0) return Validation::Invalid;
      if (require_canonical && index != 0 &&
          set.leaderboards[index - 1].id >= leaderboard.id)
        return Validation::Invalid;
      item_ids.push_back(leaderboard.id);
      result = merge(text(leaderboard.title, kTitleMax),
                     text(leaderboard.description, kDescriptionMax));
      result = merge(result, definition(leaderboard.definition));
      if (result != Validation::Valid) return result;
      if (!add_size(total, kLeaderboardFixedSize) ||
          !add_lp_size(total, leaderboard.title) ||
          !add_lp_size(total, leaderboard.description) ||
          !add_lp_size(total, leaderboard.definition))
        return Validation::TooLarge;
    }
  }

  if (core_count != 1) return Validation::Invalid;
  auto has_duplicate = [](std::vector<std::uint32_t>& ids) {
    std::sort(ids.begin(), ids.end());
    return std::adjacent_find(ids.begin(), ids.end()) != ids.end();
  };
  if (has_duplicate(set_ids) || has_duplicate(item_ids))
    return Validation::Invalid;
  if (encoded_size != nullptr) *encoded_size = total;
  return Validation::Valid;
}

void canonicalize(CatalogSnapshot& snapshot) {
  std::sort(snapshot.sets.begin(), snapshot.sets.end(),
            [](const CatalogSet& left, const CatalogSet& right) {
              return std::pair(left.type, left.id) < std::pair(right.type, right.id);
            });
  for (CatalogSet& set : snapshot.sets) {
    std::sort(set.achievements.begin(), set.achievements.end(),
              [](const CatalogAchievement& left, const CatalogAchievement& right) {
                return left.id < right.id;
              });
    std::sort(set.leaderboards.begin(), set.leaderboards.end(),
              [](const CatalogLeaderboard& left, const CatalogLeaderboard& right) {
                return left.id < right.id;
              });
  }
}

class Writer {
 public:
  explicit Writer(std::vector<std::uint8_t>& bytes) noexcept : bytes_(bytes) {}

  void u8(std::uint8_t value) noexcept { bytes_[offset_++] = value; }
  void u16(std::uint16_t value) noexcept {
    u8(static_cast<std::uint8_t>(value));
    u8(static_cast<std::uint8_t>(value >> 8));
  }
  void u32(std::uint32_t value) noexcept {
    u16(static_cast<std::uint16_t>(value));
    u16(static_cast<std::uint16_t>(value >> 16));
  }
  void i32(std::int32_t value) noexcept { u32(static_cast<std::uint32_t>(value)); }
  void i64(std::int64_t value) noexcept {
    const std::uint64_t bits = static_cast<std::uint64_t>(value);
    u32(static_cast<std::uint32_t>(bits));
    u32(static_cast<std::uint32_t>(bits >> 32));
  }
  void raw(const void* data, std::size_t size) noexcept {
    if (size != 0) std::memcpy(bytes_.data() + offset_, data, size);
    offset_ += size;
  }
  void lp(const std::string& value) noexcept {
    u32(static_cast<std::uint32_t>(value.size()));
    raw(value.data(), value.size());
  }
 private:
  std::vector<std::uint8_t>& bytes_;
  std::size_t offset_ = 0;
};

void encode(const CatalogSnapshot& snapshot, std::size_t encoded_size,
            std::vector<std::uint8_t>& bytes) {
  bytes.resize(encoded_size);
  Writer writer(bytes);
  writer.raw(kMagic.data(), kMagic.size());
  writer.u16(kVersion);
  writer.u16(static_cast<std::uint16_t>(kHeaderSize));
  writer.u32(static_cast<std::uint32_t>(encoded_size));
  writer.u32(snapshot.game_id);
  writer.u32(snapshot.console_id);
  writer.u32(snapshot.session_game_id);
  writer.u32(static_cast<std::uint32_t>(snapshot.sets.size()));
  std::size_t achievements = 0;
  std::size_t leaderboards = 0;
  for (const CatalogSet& set : snapshot.sets) {
    achievements += set.achievements.size();
    leaderboards += set.leaderboards.size();
  }
  writer.u32(static_cast<std::uint32_t>(achievements));
  writer.u32(static_cast<std::uint32_t>(leaderboards));
  writer.lp(snapshot.title);
  writer.lp(snapshot.image_name);
  writer.lp(snapshot.image_url);
  writer.lp(snapshot.rich_presence);
  for (const CatalogSet& set : snapshot.sets) {
    writer.u32(set.id);
    writer.u32(set.game_id);
    writer.u8(static_cast<std::uint8_t>(set.type));
    writer.u8(0);
    writer.u8(0);
    writer.u8(0);
    writer.u32(static_cast<std::uint32_t>(set.achievements.size()));
    writer.u32(static_cast<std::uint32_t>(set.leaderboards.size()));
    writer.lp(set.title);
    writer.lp(set.image_name);
    writer.lp(set.image_url);
    for (const CatalogAchievement& achievement : set.achievements) {
      writer.u32(achievement.id);
      writer.u32(achievement.points);
      writer.u8(static_cast<std::uint8_t>(achievement.category));
      writer.u8(static_cast<std::uint8_t>(achievement.type));
      writer.u16(0);
      writer.i64(achievement.server_updated);
      writer.raw(achievement.definition_digest.data(), achievement.definition_digest.size());
      writer.lp(achievement.title);
      writer.lp(achievement.description);
      writer.lp(achievement.definition);
      writer.lp(achievement.badge_name);
      writer.lp(achievement.badge_url);
      writer.lp(achievement.badge_locked_url);
    }
    for (const CatalogLeaderboard& leaderboard : set.leaderboards) {
      writer.u32(leaderboard.id);
      writer.i32(leaderboard.format);
      std::uint8_t flags = leaderboard.lower_is_better ? 1 : 0;
      if (leaderboard.hidden) flags |= 2;
      writer.u8(flags);
      writer.u8(0);
      writer.u8(0);
      writer.u8(0);
      writer.lp(leaderboard.title);
      writer.lp(leaderboard.description);
      writer.lp(leaderboard.definition);
    }
  }
}

class Reader {
 public:
  Reader(const void* data, std::size_t size) noexcept
      : bytes_(static_cast<const std::uint8_t*>(data)), size_(size) {}

  bool raw(void* out, std::size_t count) noexcept {
    if (count > size_ - offset_) return false;
    if (count != 0) std::memcpy(out, bytes_ + offset_, count);
    offset_ += count;
    return true;
  }
  bool u8(std::uint8_t& value) noexcept {
    if (offset_ == size_) return false;
    value = bytes_[offset_++];
    return true;
  }
  bool u16(std::uint16_t& value) noexcept {
    std::uint8_t low = 0;
    std::uint8_t high = 0;
    if (!u8(low) || !u8(high)) return false;
    value = static_cast<std::uint16_t>(low) |
            static_cast<std::uint16_t>(static_cast<std::uint16_t>(high) << 8);
    return true;
  }
  bool u32(std::uint32_t& value) noexcept {
    std::uint16_t low = 0;
    std::uint16_t high = 0;
    if (!u16(low) || !u16(high)) return false;
    value = static_cast<std::uint32_t>(low) |
            (static_cast<std::uint32_t>(high) << 16);
    return true;
  }
  bool i32(std::int32_t& value) noexcept {
    std::uint32_t bits = 0;
    if (!u32(bits)) return false;
    value = static_cast<std::int32_t>(bits);
    return true;
  }
  bool i64(std::int64_t& value) noexcept {
    std::uint32_t low = 0;
    std::uint32_t high = 0;
    if (!u32(low) || !u32(high)) return false;
    const std::uint64_t bits = static_cast<std::uint64_t>(low) |
                               (static_cast<std::uint64_t>(high) << 32);
    value = static_cast<std::int64_t>(bits);
    return true;
  }
  bool lp(std::string& value, std::size_t maximum) {
    std::uint32_t length = 0;
    if (!u32(length) || length > maximum || length > size_ - offset_) return false;
    value.assign(reinterpret_cast<const char*>(bytes_ + offset_), length);
    offset_ += length;
    return true;
  }
  std::size_t offset() const noexcept { return offset_; }

 private:
  const std::uint8_t* bytes_;
  std::size_t size_;
  std::size_t offset_ = 0;
};

bool decode(const void* data, std::size_t size, CatalogSnapshot& snapshot) {
  if (data == nullptr || size < kHeaderSize || size > PERSISTENT_STORAGE_FILE_MAX_SIZE)
    return false;
  Reader reader(data, size);
  std::array<std::uint8_t, 8> magic{};
  std::uint16_t version = 0;
  std::uint16_t header_size = 0;
  std::uint32_t total_size = 0;
  std::uint32_t set_count = 0;
  std::uint32_t achievement_count = 0;
  std::uint32_t leaderboard_count = 0;
  if (!reader.raw(magic.data(), magic.size()) || !reader.u16(version) ||
      !reader.u16(header_size) || !reader.u32(total_size) ||
      !reader.u32(snapshot.game_id) || !reader.u32(snapshot.console_id) ||
      !reader.u32(snapshot.session_game_id) || !reader.u32(set_count) ||
      !reader.u32(achievement_count) || !reader.u32(leaderboard_count) ||
      magic != kMagic || version != kVersion || header_size != kHeaderSize ||
      total_size != size || set_count > kSetMax || achievement_count > kAchievementMax ||
      leaderboard_count > kLeaderboardMax)
    return false;
  if (!reader.lp(snapshot.title, kTitleMax) ||
      !reader.lp(snapshot.image_name, kImageNameMax) ||
      !reader.lp(snapshot.image_url, kUrlMax) ||
      !reader.lp(snapshot.rich_presence, kRichPresenceMax))
    return false;

  snapshot.sets.reserve(set_count);
  std::size_t decoded_achievements = 0;
  std::size_t decoded_leaderboards = 0;
  for (std::uint32_t set_index = 0; set_index < set_count; ++set_index) {
    CatalogSet set;
    std::uint8_t type = 0;
    std::array<std::uint8_t, 3> reserved{};
    std::uint32_t set_achievement_count = 0;
    std::uint32_t set_leaderboard_count = 0;
    if (!reader.u32(set.id) || !reader.u32(set.game_id) || !reader.u8(type) ||
        !reader.raw(reserved.data(), reserved.size()) ||
        !reader.u32(set_achievement_count) || !reader.u32(set_leaderboard_count) ||
        reserved != std::array<std::uint8_t, 3>{} ||
        set_achievement_count > achievement_count - decoded_achievements ||
        set_leaderboard_count > leaderboard_count - decoded_leaderboards ||
        !reader.lp(set.title, kTitleMax) || !reader.lp(set.image_name, kImageNameMax) ||
        !reader.lp(set.image_url, kUrlMax))
      return false;
    set.type = static_cast<CatalogSetType>(type);
    set.achievements.reserve(set_achievement_count);
    set.leaderboards.reserve(set_leaderboard_count);

    for (std::uint32_t index = 0; index < set_achievement_count; ++index) {
      CatalogAchievement achievement;
      std::uint8_t category = 0;
      std::uint8_t achievement_type = 0;
      std::uint16_t reserved16 = 0;
      if (!reader.u32(achievement.id) || !reader.u32(achievement.points) ||
          !reader.u8(category) || !reader.u8(achievement_type) ||
          !reader.u16(reserved16) || !reader.i64(achievement.server_updated) ||
          !reader.raw(achievement.definition_digest.data(),
                      achievement.definition_digest.size()) ||
          reserved16 != 0 || !reader.lp(achievement.title, kTitleMax) ||
          !reader.lp(achievement.description, kDescriptionMax) ||
          !reader.lp(achievement.definition, kDefinitionMax) ||
          !reader.lp(achievement.badge_name, kImageNameMax) ||
          !reader.lp(achievement.badge_url, kUrlMax) ||
          !reader.lp(achievement.badge_locked_url, kUrlMax))
        return false;
      achievement.category = static_cast<CatalogAchievementCategory>(category);
      achievement.type = static_cast<CatalogAchievementType>(achievement_type);
      set.achievements.push_back(std::move(achievement));
    }
    decoded_achievements += set_achievement_count;

    for (std::uint32_t index = 0; index < set_leaderboard_count; ++index) {
      CatalogLeaderboard leaderboard;
      std::uint8_t flags = 0;
      std::array<std::uint8_t, 3> reserved3{};
      if (!reader.u32(leaderboard.id) || !reader.i32(leaderboard.format) ||
          !reader.u8(flags) || !reader.raw(reserved3.data(), reserved3.size()) ||
          (flags & ~std::uint8_t{3}) != 0 ||
          reserved3 != std::array<std::uint8_t, 3>{} ||
          !reader.lp(leaderboard.title, kTitleMax) ||
          !reader.lp(leaderboard.description, kDescriptionMax) ||
          !reader.lp(leaderboard.definition, kDefinitionMax))
        return false;
      leaderboard.lower_is_better = (flags & 1) != 0;
      leaderboard.hidden = (flags & 2) != 0;
      set.leaderboards.push_back(std::move(leaderboard));
    }
    decoded_leaderboards += set_leaderboard_count;
    snapshot.sets.push_back(std::move(set));
  }

  if (decoded_achievements != achievement_count ||
      decoded_leaderboards != leaderboard_count || reader.offset() != size)
    return false;
  std::size_t validated_size = 0;
  return validate_snapshot(snapshot, true, &validated_size) == Validation::Valid &&
         validated_size == size;
}

int storage_result_value(const PersistentStorageResult& result) noexcept {
  static_assert(sizeof(PersistentStorageResult) == sizeof(int));
  int value = 0;
  std::memcpy(&value, &result, sizeof(value));
  return value;
}

CatalogStateResult map_result(int result) noexcept {
  switch (result) {
    case static_cast<int>(PERSISTENT_STORAGE_OK):
      return CatalogStateResult::Ok;
    case static_cast<int>(PERSISTENT_STORAGE_NOT_FOUND):
      return CatalogStateResult::NotFound;
    case static_cast<int>(PERSISTENT_STORAGE_INVALID_ARGUMENT):
      return CatalogStateResult::InvalidArgument;
    case static_cast<int>(PERSISTENT_STORAGE_TOO_LARGE):
      return CatalogStateResult::TooLarge;
    case static_cast<int>(PERSISTENT_STORAGE_QUOTA_EXCEEDED):
      return CatalogStateResult::QuotaExceeded;
    case static_cast<int>(PERSISTENT_STORAGE_CORRUPT):
      return CatalogStateResult::Corrupt;
    case static_cast<int>(PERSISTENT_STORAGE_IO_ERROR):
      return CatalogStateResult::IoError;
  }
  return CatalogStateResult::Unavailable;
}

}  // namespace

CatalogState::CatalogState(ModContext* context,
                           const PersistentStorageService* storage) noexcept
    : creator_thread_(std::this_thread::get_id()), context_(context), storage_(storage) {}

CatalogState::~CatalogState() { clear_current(); }

CatalogStateResult CatalogState::load() noexcept {
  if (!on_creator_thread()) return CatalogStateResult::Unavailable;
  if (!accepting_) return CatalogStateResult::Unavailable;
  try {
    return load_impl();
  } catch (const std::bad_alloc&) {
    return CatalogStateResult::IoError;
  } catch (...) {
    return CatalogStateResult::IoError;
  }
}

CatalogStateResult CatalogState::load_impl() {
  if (!valid_storage()) return CatalogStateResult::Unavailable;
  ResourceBuffer buffer = RESOURCE_BUFFER_INIT;
  const PersistentStorageResult result = storage_->read(context_, kPath, &buffer);
  const int result_value = storage_result_value(result);
  if (result_value != static_cast<int>(PERSISTENT_STORAGE_OK))
    return map_result(result_value);

  CatalogSnapshot decoded;
  bool valid = false;
  try {
    valid = decode(buffer.data, buffer.size, decoded);
  } catch (...) {
    storage_->free(context_, &buffer);
    throw;
  }
  storage_->free(context_, &buffer);
  if (!valid) return CatalogStateResult::Corrupt;

  using std::swap;
  swap(current_, decoded);
  has_current_ = true;
  return CatalogStateResult::Ok;
}

CatalogStateResult CatalogState::store(const CatalogSnapshot& candidate) noexcept {
  if (!on_creator_thread()) return CatalogStateResult::Unavailable;
  if (!accepting_) return CatalogStateResult::Unavailable;
  try {
    return store_impl(candidate);
  } catch (const std::bad_alloc&) {
    return CatalogStateResult::IoError;
  } catch (...) {
    return CatalogStateResult::IoError;
  }
}

CatalogStateResult CatalogState::validate(const CatalogSnapshot& candidate) noexcept {
  try {
    const Validation validation = validate_snapshot(candidate, false, nullptr);
    if (validation == Validation::Invalid) return CatalogStateResult::InvalidArgument;
    if (validation == Validation::TooLarge) return CatalogStateResult::TooLarge;
    return CatalogStateResult::Ok;
  } catch (const std::bad_alloc&) {
    return CatalogStateResult::IoError;
  } catch (...) {
    return CatalogStateResult::IoError;
  }
}

CatalogStateResult CatalogState::store_impl(const CatalogSnapshot& candidate) {
  if (!valid_storage()) return CatalogStateResult::Unavailable;
  std::size_t encoded_size = 0;
  const Validation validation = validate_snapshot(candidate, false, &encoded_size);
  if (validation == Validation::Invalid) return CatalogStateResult::InvalidArgument;
  if (validation == Validation::TooLarge) return CatalogStateResult::TooLarge;

  CatalogSnapshot canonical = candidate;
  canonicalize(canonical);
  std::vector<std::uint8_t> encoded;
  encode(canonical, encoded_size, encoded);
  const PersistentStorageResult result =
      storage_->write(context_, kPath, encoded.data(), encoded.size());
  const int result_value = storage_result_value(result);
  if (result_value != static_cast<int>(PERSISTENT_STORAGE_OK))
    return map_result(result_value);

  using std::swap;
  swap(current_, canonical);
  has_current_ = true;
  return CatalogStateResult::Ok;
}

CatalogStateResult CatalogState::view(CatalogView* out) const noexcept {
  if (!on_creator_thread()) return CatalogStateResult::Unavailable;
  if (!accepting_) return CatalogStateResult::Unavailable;
  if (!valid_storage()) return CatalogStateResult::Unavailable;
  if (out == nullptr) return CatalogStateResult::InvalidArgument;
  *out = CatalogView{};
  if (!has_current_) return CatalogStateResult::NotFound;
  out->snapshot = &current_;
  const auto core = std::find_if(current_.sets.begin(), current_.sets.end(),
                                 [](const CatalogSet& set) {
                                   return set.type == CatalogSetType::Core;
                                 });
  if (core == current_.sets.end()) return CatalogStateResult::Corrupt;
  out->active_core = &*core;
  return CatalogStateResult::Ok;
}

CatalogStateResult CatalogState::remove() noexcept {
  if (!on_creator_thread()) return CatalogStateResult::Unavailable;
  if (!accepting_) return CatalogStateResult::Unavailable;
  if (!valid_storage()) return CatalogStateResult::Unavailable;
  const PersistentStorageResult result = storage_->remove(context_, kPath);
  const int result_value = storage_result_value(result);
  if (result_value == static_cast<int>(PERSISTENT_STORAGE_OK) ||
      result_value == static_cast<int>(PERSISTENT_STORAGE_NOT_FOUND))
    clear_current();
  return map_result(result_value);
}

CatalogStateResult CatalogState::shutdown() noexcept {
  if (!on_creator_thread()) return CatalogStateResult::Unavailable;
  clear_current();
  accepting_ = false;
  return CatalogStateResult::Ok;
}

bool CatalogState::on_creator_thread() const noexcept {
  return std::this_thread::get_id() == creator_thread_;
}

bool CatalogState::valid_storage() const noexcept {
  return context_ != nullptr && storage_ != nullptr &&
         storage_->header.struct_size >= sizeof(PersistentStorageService) &&
         storage_->header.major_version == PERSISTENT_STORAGE_SERVICE_MAJOR &&
         storage_->header.minor_version >= PERSISTENT_STORAGE_SERVICE_MINOR &&
         storage_->read != nullptr && storage_->free != nullptr &&
         storage_->write != nullptr && storage_->remove != nullptr;
}

void CatalogState::clear_current() noexcept {
  current_ = CatalogSnapshot{};
  has_current_ = false;
}

}  // namespace dusk::ra::core
