#include "catalog_persistent_storage_fake.h"
#include "catalog_state.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using dusk::ra::core::CatalogAchievement;
using dusk::ra::core::CatalogAchievementCategory;
using dusk::ra::core::CatalogAchievementType;
using dusk::ra::core::CatalogLeaderboard;
using dusk::ra::core::CatalogSet;
using dusk::ra::core::CatalogSetType;
using dusk::ra::core::CatalogSnapshot;
using dusk::ra::core::CatalogState;
using dusk::ra::core::CatalogStateResult;
using dusk::ra::core::CatalogView;

int failures = 0;

void check(bool value, const char* expression, int line) {
  if (!value) {
    std::cerr << "check failed at line " << line << ": " << expression << '\n';
    ++failures;
  }
}

#define CHECK(value) check((value), #value, __LINE__)

alignas(std::max_align_t) std::array<std::uint8_t, 8> context_storage{};
ModContext* const context = reinterpret_cast<ModContext*>(context_storage.data());

CatalogAchievement achievement(std::uint32_t id, std::string definition = "A") {
  CatalogAchievement value;
  value.id = id;
  value.points = id + 3;
  value.category = CatalogAchievementCategory::Core;
  value.type = CatalogAchievementType::Standard;
  value.server_updated = 123;
  value.definition_digest.fill(static_cast<std::uint8_t>(id));
  value.title = "Achievement " + std::to_string(id);
  value.description = "Description";
  value.definition = std::move(definition);
  value.badge_name = "badge";
  value.badge_url = "https://example.invalid/badge";
  value.badge_locked_url = "https://example.invalid/locked";
  return value;
}

CatalogLeaderboard leaderboard(std::uint32_t id, std::string definition = "L") {
  CatalogLeaderboard value;
  value.id = id;
  value.format = -7;
  value.lower_is_better = true;
  value.hidden = true;
  value.title = "Leaderboard " + std::to_string(id);
  value.description = "Description";
  value.definition = std::move(definition);
  return value;
}

CatalogSet set(std::uint32_t id, CatalogSetType type) {
  CatalogSet value;
  value.id = id;
  value.game_id = 3934;
  value.type = type;
  value.title = "Set " + std::to_string(id);
  value.image_name = "set-image";
  value.image_url = "https://example.invalid/set";
  return value;
}

CatalogSnapshot snapshot() {
  CatalogSnapshot value;
  value.game_id = 3934;
  value.console_id = 16;
  value.session_game_id = 3934;
  value.title = "Synthetic Game";
  value.image_name = "game-image";
  value.image_url = "https://example.invalid/game";
  value.rich_presence = "Synthetic presence";
  CatalogSet core = set(10, CatalogSetType::Core);
  core.achievements.push_back(achievement(10));
  core.leaderboards.push_back(leaderboard(10010));
  value.sets.push_back(std::move(core));
  return value;
}

CatalogSnapshot golden_snapshot() {
  CatalogSnapshot value;
  value.game_id = 3934;
  value.console_id = 16;
  value.session_game_id = 3934;
  CatalogSet core;
  core.id = 1;
  core.game_id = 3934;
  core.type = CatalogSetType::Core;
  CatalogAchievement item;
  item.id = 2;
  item.points = 5;
  item.definition = "d";
  core.achievements.push_back(std::move(item));
  value.sets.push_back(std::move(core));
  return value;
}

bool init(CatalogPersistentStorageFake& fake) {
  const bool ok = catalog_persistent_storage_fake_init(&fake, context);
  CHECK(ok);
  return ok;
}

std::vector<std::uint8_t> slot(const CatalogPersistentStorageFake& fake) {
  return {fake.slot, fake.slot + fake.slot_size};
}

std::string current_title(CatalogState& state) {
  CatalogView view;
  if (state.view(&view) != CatalogStateResult::Ok) return {};
  return view.snapshot->title;
}

void put_u32(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value) {
  bytes[offset] = static_cast<std::uint8_t>(value);
  bytes[offset + 1] = static_cast<std::uint8_t>(value >> 8);
  bytes[offset + 2] = static_cast<std::uint8_t>(value >> 16);
  bytes[offset + 3] = static_cast<std::uint8_t>(value >> 24);
}

std::uint32_t get_u32(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
  return static_cast<std::uint32_t>(bytes[offset]) |
         (static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
         (static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
         (static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
}

void skip_lp(const std::vector<std::uint8_t>& bytes, std::size_t& offset) {
  offset += 4 + get_u32(bytes, offset);
}

struct Layout {
  std::vector<std::size_t> sets;
  std::vector<std::size_t> achievements;
  std::vector<std::size_t> leaderboards;
};

Layout layout(const std::vector<std::uint8_t>& bytes) {
  Layout result;
  std::size_t offset = 40;
  for (int i = 0; i < 4; ++i) skip_lp(bytes, offset);
  const std::uint32_t set_count = get_u32(bytes, 28);
  for (std::uint32_t set_index = 0; set_index < set_count; ++set_index) {
    result.sets.push_back(offset);
    const std::uint32_t achievement_count = get_u32(bytes, offset + 12);
    const std::uint32_t leaderboard_count = get_u32(bytes, offset + 16);
    offset += 20;
    for (int i = 0; i < 3; ++i) skip_lp(bytes, offset);
    for (std::uint32_t index = 0; index < achievement_count; ++index) {
      result.achievements.push_back(offset);
      offset += 52;
      for (int i = 0; i < 6; ++i) skip_lp(bytes, offset);
    }
    for (std::uint32_t index = 0; index < leaderboard_count; ++index) {
      result.leaderboards.push_back(offset);
      offset += 12;
      for (int i = 0; i < 3; ++i) skip_lp(bytes, offset);
    }
  }
  CHECK(offset == bytes.size());
  return result;
}

void expect_corrupt(CatalogPersistentStorageFake& fake,
                    const std::vector<std::uint8_t>& bytes) {
  CHECK(catalog_persistent_storage_fake_set_slot(&fake, bytes.data(), bytes.size()));
  const unsigned int frees = fake.free_calls;
  const unsigned int removes = fake.remove_calls;
  CatalogState state(context, &fake.service);
  CHECK(state.load() == CatalogStateResult::Corrupt);
  CHECK(fake.free_calls == frees + 1);
  CHECK(fake.free_wiped);
  CHECK(fake.remove_calls == removes);
  CatalogView view;
  CHECK(state.view(&view) == CatalogStateResult::NotFound);
}

void test_golden_roundtrip_canonical_view_remove() {
  CatalogPersistentStorageFake fake;
  if (!init(fake)) return;
  CatalogState state(context, &fake.service);
  CHECK(std::strcmp(CatalogState::kPath, "catalog/game-3934.v1") == 0);
  CHECK(state.store(golden_snapshot()) == CatalogStateResult::Ok);

  static constexpr std::array<std::uint8_t, 165> golden{{
      'D', 'U', 'S', 'K', 'C', 'A', 'T', 0, 1, 0, 40, 0, 165, 0, 0, 0,
      0x5e, 0x0f, 0, 0, 16, 0, 0, 0, 0x5e, 0x0f, 0, 0, 1, 0, 0, 0,
      1, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      1, 0, 0, 0, 0x5e, 0x0f, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0,
      0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      2, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 'd',
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  }};
  CHECK(fake.slot_size == golden.size());
  if (std::memcmp(fake.slot, golden.data(), golden.size()) != 0) {
    for (std::size_t index = 0; index < golden.size(); ++index) {
      if (fake.slot[index] != golden[index]) {
        std::cerr << "golden mismatch at byte " << index << '\n';
        break;
      }
    }
    CHECK(false);
  }

  CatalogSnapshot unordered = snapshot();
  unordered.title = "Canonical";
  unordered.sets[0].achievements.push_back(
      achievement(3, std::string("\xc0\xff", 2)));
  unordered.sets[0].achievements.push_back(achievement(7));
  unordered.sets[0].leaderboards.push_back(leaderboard(10002));
  CatalogSet exclusive = set(20, CatalogSetType::Exclusive);
  exclusive.achievements.push_back(achievement(30));
  CatalogSet bonus = set(30, CatalogSetType::Bonus);
  bonus.leaderboards.push_back(leaderboard(10030));
  unordered.sets.insert(unordered.sets.begin(), std::move(exclusive));
  unordered.sets.insert(unordered.sets.begin(), std::move(bonus));
  CHECK(state.store(unordered) == CatalogStateResult::Ok);

  CatalogView view;
  CHECK(state.view(&view) == CatalogStateResult::Ok);
  CHECK(view.snapshot != nullptr && view.active_core != nullptr);
  CHECK(view.snapshot->sets.size() == 3);
  CHECK(view.snapshot->sets[0].type == CatalogSetType::Core);
  CHECK(view.snapshot->sets[1].type == CatalogSetType::Bonus);
  CHECK(view.snapshot->sets[2].type == CatalogSetType::Exclusive);
  CHECK(view.active_core == &view.snapshot->sets[0]);
  CHECK(view.active_core->achievements[0].id == 3);
  CHECK(view.active_core->achievements[1].id == 7);
  CHECK(view.active_core->achievements[2].id == 10);
  CHECK(view.active_core->leaderboards[0].id == 10002);
  CHECK(view.active_core->leaderboards[1].id == 10010);

  CatalogState loaded(context, &fake.service);
  CHECK(loaded.load() == CatalogStateResult::Ok);
  CHECK(fake.free_calls == 1);
  CHECK(current_title(loaded) == "Canonical");
  CHECK(loaded.view(&view) == CatalogStateResult::Ok);
  CHECK(view.snapshot->sets.size() == 3);
  CHECK(view.snapshot->sets[1].id == 30);
  CHECK(view.snapshot->sets[2].id == 20);
  CHECK(view.active_core->achievements[0].definition == std::string("\xc0\xff", 2));
  CHECK(view.active_core->achievements[0].definition_digest[0] == 3);
  CHECK(view.active_core->achievements[0].badge_name == "badge");
  CHECK(view.active_core->achievements[0].badge_url ==
        "https://example.invalid/badge");
  CHECK(view.active_core->achievements[0].badge_locked_url ==
        "https://example.invalid/locked");
  CHECK(view.active_core->leaderboards[0].format == -7);
  CHECK(view.active_core->leaderboards[0].lower_is_better);
  CHECK(view.active_core->leaderboards[0].hidden);

  CHECK(loaded.remove() == CatalogStateResult::Ok);
  CHECK(loaded.view(&view) == CatalogStateResult::NotFound);
  CHECK(loaded.remove() == CatalogStateResult::NotFound);
  catalog_persistent_storage_fake_destroy(&fake);
}

void test_malformed_schema() {
  CatalogPersistentStorageFake fake;
  if (!init(fake)) return;
  {
    CatalogState state(context, &fake.service);
    CHECK(state.store(golden_snapshot()) == CatalogStateResult::Ok);
  }
  const std::vector<std::uint8_t> valid = slot(fake);
  auto corrupt_byte = [&](std::size_t offset, std::uint8_t value) {
    std::vector<std::uint8_t> bytes = valid;
    bytes[offset] = value;
    expect_corrupt(fake, bytes);
  };
  corrupt_byte(0, 'X');
  corrupt_byte(8, 2);
  corrupt_byte(10, 39);
  corrupt_byte(12, 164);
  corrupt_byte(16, 0);
  corrupt_byte(20, 15);
  corrupt_byte(24, 0);
  corrupt_byte(28, 2);
  corrupt_byte(32, 2);
  corrupt_byte(36, 1);
  corrupt_byte(40, 0xff);
  corrupt_byte(64, 4);
  corrupt_byte(65, 1);
  corrupt_byte(68, 2);
  corrupt_byte(88, 0);
  corrupt_byte(96, 2);
  corrupt_byte(97, 4);
  corrupt_byte(98, 1);
  corrupt_byte(107, 0x80);
  corrupt_byte(148, 0);
  corrupt_byte(152, 0);

  std::vector<std::uint8_t> truncated = valid;
  truncated.pop_back();
  expect_corrupt(fake, truncated);
  std::vector<std::uint8_t> trailing = valid;
  trailing.push_back(0);
  put_u32(trailing, 12, static_cast<std::uint32_t>(trailing.size()));
  expect_corrupt(fake, trailing);
  expect_corrupt(fake, {});

  std::vector<std::uint8_t> too_large(PERSISTENT_STORAGE_FILE_MAX_SIZE + 1u, 'x');
  expect_corrupt(fake, too_large);
  catalog_persistent_storage_fake_destroy(&fake);
}

std::vector<std::uint8_t> encoded(CatalogPersistentStorageFake& fake,
                                  const CatalogSnapshot& value) {
  CatalogState state(context, &fake.service);
  CHECK(state.store(value) == CatalogStateResult::Ok);
  return slot(fake);
}

void test_malformed_order_duplicates_and_leaderboard() {
  CatalogPersistentStorageFake fake;
  if (!init(fake)) return;

  CatalogSnapshot value = snapshot();
  value.sets[0].achievements.push_back(achievement(20));
  value.sets[0].leaderboards.push_back(leaderboard(10020));
  CatalogSet bonus = set(20, CatalogSetType::Bonus);
  bonus.achievements.push_back(achievement(30));
  bonus.leaderboards.push_back(leaderboard(10030));
  value.sets.push_back(std::move(bonus));
  const std::vector<std::uint8_t> valid = encoded(fake, value);
  const Layout offsets = layout(valid);
  CHECK(offsets.sets.size() == 2);
  CHECK(offsets.achievements.size() == 3);
  CHECK(offsets.leaderboards.size() == 3);

  std::vector<std::uint8_t> bytes = valid;
  bytes[offsets.sets[0] + 8] = static_cast<std::uint8_t>(CatalogSetType::Bonus);
  bytes[offsets.sets[1] + 8] = static_cast<std::uint8_t>(CatalogSetType::Core);
  expect_corrupt(fake, bytes);

  bytes = valid;
  put_u32(bytes, offsets.sets[1], get_u32(bytes, offsets.sets[0]));
  expect_corrupt(fake, bytes);
  bytes = valid;
  put_u32(bytes, offsets.achievements[1], 5);
  expect_corrupt(fake, bytes);
  bytes = valid;
  put_u32(bytes, offsets.achievements[2], get_u32(bytes, offsets.achievements[0]));
  expect_corrupt(fake, bytes);
  bytes = valid;
  put_u32(bytes, offsets.leaderboards[1], 5);
  expect_corrupt(fake, bytes);
  bytes = valid;
  put_u32(bytes, offsets.leaderboards[2], get_u32(bytes, offsets.leaderboards[0]));
  expect_corrupt(fake, bytes);
  bytes = valid;
  put_u32(bytes, offsets.leaderboards[0], get_u32(bytes, offsets.achievements[0]));
  expect_corrupt(fake, bytes);
  bytes = valid;
  bytes[offsets.leaderboards[0] + 8] = 4;
  expect_corrupt(fake, bytes);
  bytes = valid;
  bytes[offsets.leaderboards[0] + 9] = 1;
  expect_corrupt(fake, bytes);

  CatalogSnapshot negative = snapshot();
  std::vector<std::uint8_t> leaderboard_bytes = encoded(fake, negative);
  const Layout leaderboard_offsets = layout(leaderboard_bytes);
  const std::size_t definition_length = leaderboard_offsets.leaderboards[0] + 8 + 4 + 4 + 4;
  put_u32(leaderboard_bytes, definition_length, 0);
  leaderboard_bytes.pop_back();
  put_u32(leaderboard_bytes, 12, static_cast<std::uint32_t>(leaderboard_bytes.size()));
  expect_corrupt(fake, leaderboard_bytes);

  std::vector<std::uint8_t> leaderboard_only = encoded(fake, snapshot());
  const Layout leaderboard_only_offsets = layout(leaderboard_only);
  leaderboard_only.erase(
      leaderboard_only.begin() +
          static_cast<std::ptrdiff_t>(leaderboard_only_offsets.achievements[0]),
      leaderboard_only.begin() +
          static_cast<std::ptrdiff_t>(leaderboard_only_offsets.leaderboards[0]));
  put_u32(leaderboard_only, 12,
          static_cast<std::uint32_t>(leaderboard_only.size()));
  put_u32(leaderboard_only, 32, 0);
  put_u32(leaderboard_only, leaderboard_only_offsets.sets[0] + 12, 0);
  expect_corrupt(fake, leaderboard_only);
  catalog_persistent_storage_fake_destroy(&fake);
}

void expect_invalid_preserved(CatalogState& state, CatalogPersistentStorageFake& fake,
                              const CatalogSnapshot& candidate,
                              CatalogStateResult expected) {
  const std::vector<std::uint8_t> before = slot(fake);
  const unsigned int writes = fake.write_calls;
  CHECK(state.store(candidate) == expected);
  CHECK(fake.write_calls == writes);
  CHECK(slot(fake) == before);
  CHECK(current_title(state) == "Prior");
}

void test_candidate_rules_and_string_bounds() {
  CatalogPersistentStorageFake fake;
  if (!init(fake)) return;
  CatalogState state(context, &fake.service);
  CatalogSnapshot prior = snapshot();
  prior.title = "Prior";
  CHECK(state.store(prior) == CatalogStateResult::Ok);

  auto invalid = [&](auto mutation) {
    CatalogSnapshot value = snapshot();
    mutation(value);
    expect_invalid_preserved(state, fake, value, CatalogStateResult::InvalidArgument);
  };
  invalid([](CatalogSnapshot& v) { v.game_id = 1; });
  invalid([](CatalogSnapshot& v) { v.console_id = 1; });
  invalid([](CatalogSnapshot& v) { v.session_game_id = 1; });
  invalid([](CatalogSnapshot& v) { v.sets[0].game_id = 1; });
  invalid([](CatalogSnapshot& v) { v.sets[0].id = 0; });
  invalid([](CatalogSnapshot& v) {
    v.sets[0].type = static_cast<CatalogSetType>(9);
  });
  invalid([](CatalogSnapshot& v) { v.sets[0].type = CatalogSetType::Bonus; });
  invalid([](CatalogSnapshot& v) {
    v.sets[0].achievements.clear();
    v.sets[0].leaderboards.clear();
  });
  invalid([](CatalogSnapshot& v) { v.sets[0].achievements.clear(); });
  invalid([](CatalogSnapshot& v) {
    CatalogSet second = set(11, CatalogSetType::Core);
    second.achievements.push_back(achievement(11));
    v.sets.push_back(std::move(second));
  });
  invalid([](CatalogSnapshot& v) {
    CatalogSet second = set(10, CatalogSetType::Bonus);
    v.sets.push_back(std::move(second));
  });
  invalid([](CatalogSnapshot& v) { v.sets[0].achievements[0].id = 0; });
  invalid([](CatalogSnapshot& v) {
    v.sets[0].achievements[0].category =
        static_cast<CatalogAchievementCategory>(3);
  });
  invalid([](CatalogSnapshot& v) {
    v.sets[0].achievements[0].type = static_cast<CatalogAchievementType>(9);
  });
  invalid([](CatalogSnapshot& v) { v.sets[0].achievements[0].server_updated = -1; });
  invalid([](CatalogSnapshot& v) { v.sets[0].achievements[0].definition.clear(); });
  invalid([](CatalogSnapshot& v) {
    v.sets[0].achievements[0].definition = std::string("a\0b", 3);
  });
  invalid([](CatalogSnapshot& v) {
    v.sets[0].achievements.push_back(achievement(10));
  });
  invalid([](CatalogSnapshot& v) { v.sets[0].leaderboards[0].id = 0; });
  invalid([](CatalogSnapshot& v) { v.sets[0].leaderboards[0].definition.clear(); });
  invalid([](CatalogSnapshot& v) {
    v.sets[0].leaderboards[0].definition = std::string("a\0b", 3);
  });
  invalid([](CatalogSnapshot& v) {
    v.sets[0].leaderboards.push_back(leaderboard(10010));
  });
  invalid([](CatalogSnapshot& v) {
    CatalogSet bonus = set(20, CatalogSetType::Bonus);
    bonus.achievements.push_back(achievement(10));
    v.sets.push_back(std::move(bonus));
  });
  invalid([](CatalogSnapshot& v) {
    CatalogSet bonus = set(20, CatalogSetType::Bonus);
    bonus.leaderboards.push_back(leaderboard(10010));
    v.sets.push_back(std::move(bonus));
  });
  invalid([](CatalogSnapshot& v) {
    v.sets[0].leaderboards[0].id = v.sets[0].achievements[0].id;
  });

  std::vector<std::string*> human;
  {
    CatalogSnapshot value = snapshot();
    human = {&value.title,
             &value.image_name,
             &value.rich_presence,
             &value.sets[0].title,
             &value.sets[0].image_name,
             &value.sets[0].achievements[0].title,
             &value.sets[0].achievements[0].description,
             &value.sets[0].achievements[0].badge_name,
             &value.sets[0].leaderboards[0].title,
             &value.sets[0].leaderboards[0].description};
    for (std::size_t index = 0; index < human.size(); ++index) {
      CatalogSnapshot bad = snapshot();
      std::vector<std::string*> fields{
          &bad.title,
          &bad.image_name,
          &bad.rich_presence,
          &bad.sets[0].title,
          &bad.sets[0].image_name,
          &bad.sets[0].achievements[0].title,
          &bad.sets[0].achievements[0].description,
          &bad.sets[0].achievements[0].badge_name,
          &bad.sets[0].leaderboards[0].title,
          &bad.sets[0].leaderboards[0].description};
      *fields[index] = std::string("\xc0", 1);
      expect_invalid_preserved(state, fake, bad, CatalogStateResult::InvalidArgument);
      bad = snapshot();
      fields = {&bad.title,
                &bad.image_name,
                &bad.rich_presence,
                &bad.sets[0].title,
                &bad.sets[0].image_name,
                &bad.sets[0].achievements[0].title,
                &bad.sets[0].achievements[0].description,
                &bad.sets[0].achievements[0].badge_name,
                &bad.sets[0].leaderboards[0].title,
                &bad.sets[0].leaderboards[0].description};
      *fields[index] = std::string("x\0y", 3);
      expect_invalid_preserved(state, fake, bad, CatalogStateResult::InvalidArgument);
    }
  }

  for (std::size_t index = 0; index < 4; ++index) {
    CatalogSnapshot bad = snapshot();
    std::array<std::string*, 4> urls{{
        &bad.image_url,
        &bad.sets[0].image_url,
        &bad.sets[0].achievements[0].badge_url,
        &bad.sets[0].achievements[0].badge_locked_url,
    }};
    *urls[index] = "HTTPS://example.invalid";
    expect_invalid_preserved(state, fake, bad, CatalogStateResult::InvalidArgument);
    bad = snapshot();
    urls = {{
        &bad.image_url,
        &bad.sets[0].image_url,
        &bad.sets[0].achievements[0].badge_url,
        &bad.sets[0].achievements[0].badge_locked_url,
    }};
    *urls[index] = std::string("https://x\0y", 11);
    expect_invalid_preserved(state, fake, bad, CatalogStateResult::InvalidArgument);
  }

  CatalogSnapshot maximum = snapshot();
  maximum.title.assign(512, 't');
  maximum.image_name.assign(256, 'i');
  maximum.image_url = "https://" + std::string(2040, 'u');
  maximum.rich_presence.assign(256 * 1024, 'r');
  maximum.sets[0].title.assign(512, 's');
  maximum.sets[0].image_name.assign(256, 'n');
  maximum.sets[0].image_url = "https://" + std::string(2040, 'v');
  maximum.sets[0].achievements[0].title.assign(512, 'a');
  maximum.sets[0].achievements[0].description.assign(4096, 'd');
  maximum.sets[0].achievements[0].definition.assign(64 * 1024, 'e');
  maximum.sets[0].achievements[0].badge_name.assign(256, 'b');
  maximum.sets[0].achievements[0].badge_url = "https://" + std::string(2040, 'w');
  maximum.sets[0].achievements[0].badge_locked_url =
      "https://" + std::string(2040, 'l');
  maximum.sets[0].leaderboards[0].title.assign(512, 'q');
  maximum.sets[0].leaderboards[0].description.assign(4096, 'p');
  maximum.sets[0].leaderboards[0].definition.assign(64 * 1024, 'f');
  CHECK(state.store(maximum) == CatalogStateResult::Ok);

  auto too_large = [&](auto mutation) {
    CatalogSnapshot value = snapshot();
    mutation(value);
    const std::vector<std::uint8_t> before = slot(fake);
    const std::string title_before = current_title(state);
    const unsigned int writes = fake.write_calls;
    CHECK(state.store(value) == CatalogStateResult::TooLarge);
    CHECK(fake.write_calls == writes);
    CHECK(slot(fake) == before);
    CHECK(current_title(state) == title_before);
  };
  too_large([](CatalogSnapshot& v) { v.title.assign(513, 'x'); });
  too_large([](CatalogSnapshot& v) { v.sets[0].achievements[0].description.assign(4097, 'x'); });
  too_large([](CatalogSnapshot& v) { v.image_name.assign(257, 'x'); });
  too_large([](CatalogSnapshot& v) { v.image_url = "https://" + std::string(2041, 'x'); });
  too_large([](CatalogSnapshot& v) { v.sets[0].achievements[0].definition.assign(65537, 'x'); });
  too_large([](CatalogSnapshot& v) { v.rich_presence.assign(256 * 1024 + 1, 'x'); });

  CatalogSnapshot max_counts = snapshot();
  max_counts.sets.clear();
  for (std::uint32_t id = 1; id <= 64; ++id) {
    CatalogSet item = set(id, id == 1 ? CatalogSetType::Core : CatalogSetType::Bonus);
    max_counts.sets.push_back(std::move(item));
  }
  for (std::uint32_t id = 1; id <= 4096; ++id)
    max_counts.sets[0].achievements.push_back(achievement(id, "a"));
  for (std::uint32_t id = 1; id <= 1024; ++id)
    max_counts.sets[0].leaderboards.push_back(leaderboard(10000 + id, "l"));
  CHECK(state.store(max_counts) == CatalogStateResult::Ok);

  too_large([](CatalogSnapshot& v) {
    v.sets.clear();
    for (std::uint32_t id = 1; id <= 65; ++id) {
      CatalogSet item = set(id, id == 1 ? CatalogSetType::Core : CatalogSetType::Bonus);
      if (id == 1) item.achievements.push_back(achievement(1));
      v.sets.push_back(std::move(item));
    }
  });
  too_large([](CatalogSnapshot& v) {
    v.sets[0].achievements.clear();
    for (std::uint32_t id = 1; id <= 4097; ++id)
      v.sets[0].achievements.push_back(achievement(id, "a"));
  });
  too_large([](CatalogSnapshot& v) {
    v.sets[0].leaderboards.clear();
    for (std::uint32_t id = 1; id <= 1025; ++id)
      v.sets[0].leaderboards.push_back(leaderboard(10000 + id, "l"));
  });
  too_large([](CatalogSnapshot& v) {
    v.sets[0].achievements.clear();
    for (std::uint32_t id = 1; id <= 4096; ++id)
      v.sets[0].achievements.push_back(achievement(id, std::string(512, 'x')));
  });

  catalog_persistent_storage_fake_destroy(&fake);
}

CatalogStateResult mapped(PersistentStorageResult result) {
  switch (result) {
    case PERSISTENT_STORAGE_OK:
      return CatalogStateResult::Ok;
    case PERSISTENT_STORAGE_NOT_FOUND:
      return CatalogStateResult::NotFound;
    case PERSISTENT_STORAGE_INVALID_ARGUMENT:
      return CatalogStateResult::InvalidArgument;
    case PERSISTENT_STORAGE_TOO_LARGE:
      return CatalogStateResult::TooLarge;
    case PERSISTENT_STORAGE_QUOTA_EXCEEDED:
      return CatalogStateResult::QuotaExceeded;
    case PERSISTENT_STORAGE_CORRUPT:
      return CatalogStateResult::Corrupt;
    case PERSISTENT_STORAGE_IO_ERROR:
      return CatalogStateResult::IoError;
  }
  return CatalogStateResult::Unavailable;
}

void test_result_mapping_ownership_and_preservation() {
  constexpr std::array<PersistentStorageResult, 7> results{{
      PERSISTENT_STORAGE_OK,
      PERSISTENT_STORAGE_NOT_FOUND,
      PERSISTENT_STORAGE_INVALID_ARGUMENT,
      PERSISTENT_STORAGE_TOO_LARGE,
      PERSISTENT_STORAGE_QUOTA_EXCEEDED,
      PERSISTENT_STORAGE_CORRUPT,
      PERSISTENT_STORAGE_IO_ERROR,
  }};

  for (PersistentStorageResult result : results) {
    CatalogPersistentStorageFake fake;
    if (!init(fake)) return;
    CatalogState state(context, &fake.service);
    CatalogSnapshot prior = snapshot();
    prior.title = "Prior";
    CHECK(state.store(prior) == CatalogStateResult::Ok);
    const std::vector<std::uint8_t> durable = slot(fake);

    CatalogSnapshot next = snapshot();
    next.title = "Next";
    fake.write_result = result;
    const unsigned int writes = fake.write_calls;
    CHECK(state.store(next) == mapped(result));
    CHECK(fake.write_calls == writes + 1);
    if (result == PERSISTENT_STORAGE_OK) {
      CHECK(current_title(state) == "Next");
    } else {
      CHECK(current_title(state) == "Prior");
      CHECK(slot(fake) == durable);
    }

    if (result == PERSISTENT_STORAGE_OK) {
      fake.write_result = PERSISTENT_STORAGE_OK;
      CHECK(state.store(prior) == CatalogStateResult::Ok);
    }
    fake.read_result = result;
    const std::vector<std::uint8_t> before_read = slot(fake);
    const std::string before_read_title = current_title(state);
    const unsigned int frees = fake.free_calls;
    CHECK(state.load() == mapped(result));
    CHECK(fake.free_calls == frees + (result == PERSISTENT_STORAGE_OK ? 1 : 0));
    CHECK(slot(fake) == before_read);
    CHECK(current_title(state) == before_read_title);

    fake.read_result = PERSISTENT_STORAGE_OK;
    fake.remove_result = result;
    const std::vector<std::uint8_t> before_remove = slot(fake);
    const unsigned int removes = fake.remove_calls;
    CHECK(state.remove() == mapped(result));
    CHECK(fake.remove_calls == removes + 1);
    CatalogView view;
    if (result == PERSISTENT_STORAGE_OK || result == PERSISTENT_STORAGE_NOT_FOUND)
      CHECK(state.view(&view) == CatalogStateResult::NotFound);
    else {
      CHECK(current_title(state) == "Prior");
      CHECK(slot(fake) == before_remove);
    }
    catalog_persistent_storage_fake_destroy(&fake);
  }

  CatalogPersistentStorageFake fake;
  if (!init(fake)) return;
  CatalogState state(context, &fake.service);
  CatalogSnapshot prior = snapshot();
  prior.title = "Prior";
  CHECK(state.store(prior) == CatalogStateResult::Ok);
  const std::vector<std::uint8_t> durable = slot(fake);
  fake.read_result = static_cast<PersistentStorageResult>(99);
  CHECK(state.load() == CatalogStateResult::Unavailable);
  CHECK(fake.free_calls == 0);
  CHECK(current_title(state) == "Prior");
  fake.read_result = PERSISTENT_STORAGE_OK;
  fake.write_result = static_cast<PersistentStorageResult>(99);
  CHECK(state.store(snapshot()) == CatalogStateResult::Unavailable);
  CHECK(slot(fake) == durable);
  fake.write_result = PERSISTENT_STORAGE_OK;
  fake.remove_result = static_cast<PersistentStorageResult>(99);
  CHECK(state.remove() == CatalogStateResult::Unavailable);
  CHECK(current_title(state) == "Prior");
  catalog_persistent_storage_fake_destroy(&fake);
}

void test_corrupt_load_preserves_current_and_no_remove() {
  CatalogPersistentStorageFake fake;
  if (!init(fake)) return;
  CatalogState state(context, &fake.service);
  CatalogSnapshot prior = snapshot();
  prior.title = "Prior";
  CHECK(state.store(prior) == CatalogStateResult::Ok);
  std::vector<std::uint8_t> malformed = slot(fake);
  malformed[0] = 'X';
  CHECK(catalog_persistent_storage_fake_set_slot(
      &fake, malformed.data(), malformed.size()));
  const unsigned int removes = fake.remove_calls;
  CHECK(state.load() == CatalogStateResult::Corrupt);
  CHECK(current_title(state) == "Prior");
  CHECK(fake.free_calls == 1);
  CHECK(fake.remove_calls == removes);
  catalog_persistent_storage_fake_destroy(&fake);
}

CatalogStateResult load_with(const PersistentStorageService* service,
                             ModContext* owner = context) {
  CatalogState state(owner, service);
  return state.load();
}

void test_abi_threads_shutdown_and_fake_contract() {
  CatalogPersistentStorageFake fake;
  if (!init(fake)) return;

  {
    const std::array<std::uint8_t, 3> source{{1, 2, 3}};
    CHECK(fake.service.write(context, CatalogState::kPath, source.data(), source.size()) ==
          PERSISTENT_STORAGE_OK);
    ResourceBuffer buffer = RESOURCE_BUFFER_INIT;
    CHECK(fake.service.read(context, CatalogState::kPath, &buffer) ==
          PERSISTENT_STORAGE_OK);
    CHECK(buffer.size == source.size());
    fake.service.free(nullptr, &buffer);
    CHECK(buffer.data != nullptr);
    fake.service.free(context, &buffer);
    CHECK(buffer.data == nullptr);
    CHECK(fake.free_wiped);
    fake.write_result = PERSISTENT_STORAGE_IO_ERROR;
    const std::vector<std::uint8_t> before = slot(fake);
    CHECK(fake.service.write(context, CatalogState::kPath, "x", 1) ==
          PERSISTENT_STORAGE_IO_ERROR);
    CHECK(slot(fake) == before);
    fake.write_result = PERSISTENT_STORAGE_OK;
    std::vector<std::uint8_t> oversized(PERSISTENT_STORAGE_FILE_MAX_SIZE + 1u);
    CHECK(fake.service.write(context, CatalogState::kPath, oversized.data(),
                             oversized.size()) == PERSISTENT_STORAGE_TOO_LARGE);
    CHECK(slot(fake) == before);
  }

  {
    CatalogState seed(context, &fake.service);
    CHECK(seed.store(snapshot()) == CatalogStateResult::Ok);
  }
  PersistentStorageService broken = fake.service;
  broken.read = nullptr;
  CHECK(load_with(&broken) == CatalogStateResult::Unavailable);
  broken = fake.service;
  broken.free = nullptr;
  CHECK(load_with(&broken) == CatalogStateResult::Unavailable);
  broken = fake.service;
  broken.write = nullptr;
  CHECK(load_with(&broken) == CatalogStateResult::Unavailable);
  broken = fake.service;
  broken.remove = nullptr;
  CHECK(load_with(&broken) == CatalogStateResult::Unavailable);
  broken = fake.service;
  broken.header.struct_size = sizeof(PersistentStorageService) - 1;
  CHECK(load_with(&broken) == CatalogStateResult::Unavailable);
  broken = fake.service;
  broken.header.major_version++;
  CHECK(load_with(&broken) == CatalogStateResult::Unavailable);
  broken = fake.service;
  broken.header.minor_version++;
  CHECK(load_with(&broken) == CatalogStateResult::Ok);
  CHECK(load_with(&fake.service, nullptr) == CatalogStateResult::Unavailable);
  CHECK(load_with(nullptr) == CatalogStateResult::Unavailable);

  CatalogState state(context, &fake.service);
  CatalogSnapshot prior = snapshot();
  prior.title = "Prior";
  CHECK(state.store(prior) == CatalogStateResult::Ok);
  const std::vector<std::uint8_t> durable = slot(fake);
  const unsigned int reads = fake.read_calls;
  const unsigned int frees = fake.free_calls;
  const unsigned int writes = fake.write_calls;
  const unsigned int removes = fake.remove_calls;
  std::atomic<int> unavailable{0};
  std::thread worker([&] {
    CatalogView view;
    if (state.load() == CatalogStateResult::Unavailable) ++unavailable;
    if (state.store(snapshot()) == CatalogStateResult::Unavailable) ++unavailable;
    if (state.view(&view) == CatalogStateResult::Unavailable) ++unavailable;
    if (state.remove() == CatalogStateResult::Unavailable) ++unavailable;
    if (state.shutdown() == CatalogStateResult::Unavailable) ++unavailable;
  });
  worker.join();
  CHECK(unavailable == 5);
  CHECK(fake.read_calls == reads);
  CHECK(fake.free_calls == frees);
  CHECK(fake.write_calls == writes);
  CHECK(fake.remove_calls == removes);
  CHECK(current_title(state) == "Prior");

  CHECK(state.shutdown() == CatalogStateResult::Ok);
  CHECK(state.shutdown() == CatalogStateResult::Ok);
  CHECK(fake.read_calls == reads);
  CHECK(fake.free_calls == frees);
  CHECK(fake.write_calls == writes);
  CHECK(fake.remove_calls == removes);
  CHECK(slot(fake) == durable);
  CatalogView view;
  CHECK(state.load() == CatalogStateResult::Unavailable);
  CHECK(state.store(snapshot()) == CatalogStateResult::Unavailable);
  CHECK(state.view(&view) == CatalogStateResult::Unavailable);
  CHECK(state.remove() == CatalogStateResult::Unavailable);
  CHECK(state.shutdown() == CatalogStateResult::Ok);

  CatalogState persisted(context, &fake.service);
  CHECK(persisted.load() == CatalogStateResult::Ok);
  CHECK(current_title(persisted) == "Prior");
  catalog_persistent_storage_fake_destroy(&fake);
}

}  // namespace

int main() {
  test_golden_roundtrip_canonical_view_remove();
  test_malformed_schema();
  test_malformed_order_duplicates_and_leaderboard();
  test_candidate_rules_and_string_bounds();
  test_result_mapping_ownership_and_preservation();
  test_corrupt_load_preserves_current_and_no_remove();
  test_abi_threads_shutdown_and_fake_contract();
  if (failures != 0) {
    std::cerr << failures << " catalog state checks failed\n";
    return 1;
  }
  std::cout << "catalog state checks passed\n";
  return 0;
}
