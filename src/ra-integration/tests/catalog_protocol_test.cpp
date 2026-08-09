#include "definition_identity.hpp"
#include "mapping_definition_gate.hpp"
#include "protocol/catalog_protocol.hpp"
#include "protocol/raw_catalog_enums.hpp"
#include "sha256.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

using dusk::ra::core::CatalogAchievement;
using dusk::ra::core::CatalogSet;
using dusk::ra::core::CatalogSetType;
using dusk::ra::core::CatalogSnapshot;
using dusk::ra::core::MappingDefinition;
using dusk::ra::core::MappingDefinitionGateResult;
using dusk::ra::core::MappingDefinitionStatus;
using dusk::ra::core::gate_mapping_definitions;
using dusk::ra::core::protocol::CatalogAccountView;
using dusk::ra::core::protocol::CatalogProtocolResult;
using dusk::ra::core::protocol::CatalogRequest;
using dusk::ra::core::protocol::build_fetch_game_sets_request;
using dusk::ra::core::protocol::parse_fetch_game_sets_response;

int failures = 0;

void check(bool value, const char* expression, int line) {
  if (!value) {
    std::cerr << "check failed at line " << line << ": " << expression << '\n';
    ++failures;
  }
}

#define CHECK(value) check((value), #value, __LINE__)

std::string read_file(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

std::string replace_once(std::string value, const std::string& old_value,
                         const std::string& new_value) {
  const std::size_t position = value.find(old_value);
  CHECK(position != std::string::npos);
  if (position != std::string::npos) value.replace(position, old_value.size(), new_value);
  return value;
}

const CatalogSet* find_set(const CatalogSnapshot& snapshot, CatalogSetType type) {
  for (const CatalogSet& set : snapshot.sets)
    if (set.type == type) return &set;
  return nullptr;
}

const CatalogAchievement* find_achievement(const CatalogSet& set, std::uint32_t id) {
  for (const CatalogAchievement& achievement : set.achievements)
    if (achievement.id == id) return &achievement;
  return nullptr;
}

void test_sha256() {
  CHECK(dusk::ra::core::sha256_hex("", 0) ==
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK(dusk::ra::core::sha256_hex("abc", 3) ==
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  const char multi_block[] = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  CHECK(dusk::ra::core::sha256_hex(multi_block, sizeof(multi_block) - 1) ==
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  const char nul[] = {'a', '\0', 'b'};
  CHECK(dusk::ra::core::sha256_hex(nul, sizeof(nul)) ==
        "59b271ae1bbcb1d31d41929817f4b16fb439eb4f31520b5ad1d5ce98920a7138");
  const char crlf[] = "line1\r\nline2\n";
  CHECK(dusk::ra::core::sha256_hex(crlf, sizeof(crlf) - 1) ==
        "6825eec65a7385d7b1e713ccc3ff37df54f90b38aed6edca93bddb734fad0b42");
  const char fixture_definition[] = "0=1_\xc3\xa9";
  CHECK(dusk::ra::core::sha256_hex(fixture_definition, sizeof(fixture_definition) - 1) ==
        "5bd6e57ed49bf99708900418e8095fcc7c95d923449c1cf7b263f05f2299ed62");
}

void test_request() {
  CatalogRequest request;
  CHECK(build_fetch_game_sets_request({"synthetic user", "synthetic-token"}, request) ==
        CatalogProtocolResult::Ok);
  CHECK(request.url == "https://retroachievements.org/dorequest.php");
  CHECK(request.content_type == "application/x-www-form-urlencoded");
  CHECK(dusk::ra::core::protocol::valid_fetch_game_sets_post_data(request.post_data));
  CHECK(!dusk::ra::core::protocol::valid_fetch_game_sets_post_data(
      "r=achievementsets&u=user&t=token&g=3934&r=achievementsets"));
  CHECK(!dusk::ra::core::protocol::valid_fetch_game_sets_post_data(
      "r=achievementsets&u=user&t=token&g=3934&x=unexpected"));
  CHECK(!dusk::ra::core::protocol::valid_fetch_game_sets_post_data(
      "r=achievementsets&u=user&t=token&g=1"));
  CHECK(!dusk::ra::core::protocol::valid_fetch_game_sets_post_data(
      "r=achievementsets&u=user&p=password&g=3934"));
  CHECK(!dusk::ra::core::protocol::valid_fetch_game_sets_post_data(
      "r=achievementsets&u=user&t=token&t=again&g=3934"));
  CHECK(!dusk::ra::core::protocol::valid_fetch_game_sets_post_data(
      "u=user&r=achievementsets&t=token&g=3934"));
  static constexpr char raw_nul_form[] = "r=achievementsets&u=user&t=token&g=3934\0x";
  CHECK(!dusk::ra::core::protocol::valid_fetch_game_sets_post_data(
      std::string(raw_nul_form, sizeof(raw_nul_form) - 1)));
  CatalogRequest invalid;
  CHECK(build_fetch_game_sets_request({"", "token"}, invalid) ==
        CatalogProtocolResult::InvalidArgument);
}

void test_response(std::string fixture) {
  CatalogSnapshot snapshot;
  CHECK(parse_fetch_game_sets_response(199, fixture, snapshot) ==
        CatalogProtocolResult::InvalidResponse);
  CHECK(parse_fetch_game_sets_response(300, fixture, snapshot) ==
        CatalogProtocolResult::InvalidResponse);
  CHECK(parse_fetch_game_sets_response(200, "", snapshot) ==
        CatalogProtocolResult::InvalidResponse);
  CHECK(parse_fetch_game_sets_response(200, "{", snapshot) ==
        CatalogProtocolResult::InvalidResponse);
  CHECK(!dusk::ra::core::protocol::valid_raw_catalog_enums("{\"Rarity\":1e}"));
  CHECK(dusk::ra::core::protocol::valid_raw_catalog_enums("{\"Rarity\":1.25e-2}"));
  CHECK(!dusk::ra::core::protocol::valid_raw_catalog_enums("{\"x\":1,"));
  CHECK(!dusk::ra::core::protocol::valid_raw_catalog_enums("{\"x\":1, \n\t"));
  const std::string oversized(dusk::ra::core::protocol::kMaxCatalogResponseBytes + 1, ' ');
  CHECK(parse_fetch_game_sets_response(200, oversized, snapshot) ==
        CatalogProtocolResult::InvalidResponse);
  std::string deeply_nested;
  deeply_nested.append(257, '[');
  deeply_nested.append("0");
  deeply_nested.append(257, ']');
  CHECK(!dusk::ra::core::protocol::valid_raw_catalog_enums(deeply_nested));

  const std::string unknown_set =
      replace_once(fixture, "\"Type\": \"specialty\"", "\"Type\": \"unknown\"");
  CHECK(!dusk::ra::core::protocol::valid_raw_catalog_enums(unknown_set));
  CHECK(parse_fetch_game_sets_response(200, unknown_set, snapshot) ==
        CatalogProtocolResult::InvalidResponse);
  const std::string unknown_type =
      replace_once(fixture, "\"Type\": \"progression\"", "\"Type\": \"something_else\"");
  CHECK(!dusk::ra::core::protocol::valid_raw_catalog_enums(unknown_type));
  CHECK(parse_fetch_game_sets_response(200, unknown_type, snapshot) ==
        CatalogProtocolResult::InvalidResponse);
  const std::string escaped_achievement_type_key =
      replace_once(fixture, "\"Type\": \"progression\"",
                   "\"T\\u0079pe\": \"something_else\"");
  CHECK(!dusk::ra::core::protocol::valid_raw_catalog_enums(escaped_achievement_type_key));
  CHECK(parse_fetch_game_sets_response(200, escaped_achievement_type_key, snapshot) ==
        CatalogProtocolResult::InvalidResponse);
  const std::string missing_achievement_type = replace_once(
      fixture, "\"Modified\": 2,\n          \"Type\": \"progression\"", "\"Modified\": 2");
  CatalogSnapshot missing_achievement_type_snapshot;
  CHECK(dusk::ra::core::protocol::valid_raw_catalog_enums(missing_achievement_type));
  CHECK(parse_fetch_game_sets_response(200, missing_achievement_type,
                                       missing_achievement_type_snapshot) ==
        CatalogProtocolResult::Ok);
  const CatalogSet* missing_type_core =
      find_set(missing_achievement_type_snapshot, CatalogSetType::Core);
  CHECK(missing_type_core != nullptr);
  if (missing_type_core) {
    const CatalogAchievement* missing_type_achievement =
        find_achievement(*missing_type_core, 101);
    CHECK(missing_type_achievement != nullptr);
    if (missing_type_achievement) {
      CHECK(missing_type_achievement->type ==
            dusk::ra::core::CatalogAchievementType::Standard);
    }
  }
  const std::string null_achievement_type =
      replace_once(fixture, "\"Type\": \"progression\"", "\"Type\": null");
  CatalogSnapshot null_type_snapshot;
  CHECK(dusk::ra::core::protocol::valid_raw_catalog_enums(null_achievement_type));
  CHECK(parse_fetch_game_sets_response(200, null_achievement_type, null_type_snapshot) ==
        CatalogProtocolResult::Ok);
  const CatalogSet* null_type_core = find_set(null_type_snapshot, CatalogSetType::Core);
  CHECK(null_type_core != nullptr);
  if (null_type_core) {
    const CatalogAchievement* null_type_achievement = find_achievement(*null_type_core, 101);
    CHECK(null_type_achievement != nullptr);
    if (null_type_achievement)
      CHECK(null_type_achievement->type == dusk::ra::core::CatalogAchievementType::Standard);
  }
  const std::string unknown_flags = replace_once(fixture, "\"Flags\": 5", "\"Flags\": 9");
  CHECK(!dusk::ra::core::protocol::valid_raw_catalog_enums(unknown_flags));
  CHECK(parse_fetch_game_sets_response(200, unknown_flags, snapshot) ==
        CatalogProtocolResult::InvalidResponse);
  const std::string nul_escape = replace_once(fixture, "0=1_\\u00e9", "0=1_\\u0000");
  CHECK(!dusk::ra::core::protocol::valid_raw_catalog_enums(nul_escape));
  CHECK(parse_fetch_game_sets_response(200, nul_escape, snapshot) ==
        CatalogProtocolResult::InvalidResponse);

  {
    std::string owned = fixture;
    CHECK(parse_fetch_game_sets_response(200, owned, snapshot) == CatalogProtocolResult::Ok);
    owned.assign(owned.size(), 'x');
  }
  CHECK(snapshot.game_id == 3934 && snapshot.console_id == 16 &&
        snapshot.session_game_id == 3934 && snapshot.rich_presence == "Display: Synthetic");
  const CatalogSet* core = find_set(snapshot, CatalogSetType::Core);
  const CatalogSet* specialty = find_set(snapshot, CatalogSetType::Specialty);
  CHECK(core != nullptr && specialty != nullptr);
  if (!core || !specialty) return;
  const CatalogAchievement* core_achievement = find_achievement(*core, 101);
  const CatalogAchievement* unofficial = find_achievement(*core, 202);
  CHECK(core_achievement != nullptr && unofficial != nullptr);
  if (!core_achievement || !unofficial) return;
  CHECK(core_achievement->definition == "0=1_\xc3\xa9");
  CHECK(core_achievement->definition_digest ==
        dusk::ra::core::definition_identity(core_achievement->definition));
  CHECK(core_achievement->server_updated == 2 && !core_achievement->badge_name.empty() &&
        core_achievement->badge_url == "https://example.invalid/badge.png" &&
        core_achievement->badge_locked_url == "https://example.invalid/badge-lock.png");
  CHECK(unofficial->category == dusk::ra::core::CatalogAchievementCategory::Unofficial &&
        unofficial->type == dusk::ra::core::CatalogAchievementType::Missable);
  CHECK(core->leaderboards.size() == 1 && core->leaderboards[0].id == 404 &&
        core->leaderboards[0].lower_is_better && !core->leaderboards[0].hidden);

  std::vector<MappingDefinitionStatus> statuses;
  const MappingDefinition matched{101, core_achievement->definition_digest};
  MappingDefinition changed{202, unofficial->definition_digest};
  changed.expected_digest[0] ^= 1;
  const MappingDefinition missing{999, core_achievement->definition_digest};
  const MappingDefinition non_core{303, core_achievement->definition_digest};
  CHECK(gate_mapping_definitions(snapshot, {matched, changed, missing, non_core}, statuses) ==
        MappingDefinitionGateResult::Ok);
  CHECK((statuses == std::vector<MappingDefinitionStatus>{
      MappingDefinitionStatus::Matched, MappingDefinitionStatus::Changed,
      MappingDefinitionStatus::Missing, MappingDefinitionStatus::NonCore}));
  CHECK(gate_mapping_definitions(snapshot, {matched, matched}, statuses) ==
        MappingDefinitionGateResult::Ok);
  CHECK((statuses == std::vector<MappingDefinitionStatus>{
      MappingDefinitionStatus::DuplicateMapping, MappingDefinitionStatus::DuplicateMapping}));
  CatalogSnapshot stale_digest = snapshot;
  for (CatalogSet& set : stale_digest.sets) {
    if (set.type != CatalogSetType::Core) continue;
    for (CatalogAchievement& achievement : set.achievements) {
      if (achievement.id == matched.achievement_id) achievement.definition.push_back('x');
    }
  }
  statuses = {MappingDefinitionStatus::Matched};
  CHECK(gate_mapping_definitions(stale_digest, {matched}, statuses) ==
        MappingDefinitionGateResult::InvalidSnapshot);
  CHECK(statuses.empty());
  CHECK(gate_mapping_definitions(snapshot, {{0, {}}}, statuses) ==
        MappingDefinitionGateResult::InvalidArgument);
  std::vector<MappingDefinition> too_many(4097, matched);
  CHECK(gate_mapping_definitions(snapshot, too_many, statuses) ==
        MappingDefinitionGateResult::TooLarge);
}

}  // namespace

int main() {
  const std::string fixture = read_file("tests/fixtures/ra-game-sets.json");
  CHECK(!fixture.empty());
  test_sha256();
  test_request();
  test_response(fixture);
  if (failures != 0) return EXIT_FAILURE;
  std::cout << "ra-core catalog protocol tests: passed\n";
  return EXIT_SUCCESS;
}
