#include "protocol/catalog_protocol.hpp"

#include "protocol/raw_catalog_enums.hpp"
#include "sha256.hpp"

extern "C" {
#include "rc_api_runtime.h"
}

#include <array>
#include <cstring>
#include <memory>
#include <new>
#include <utility>
#include <vector>

namespace dusk::ra::core::protocol {
namespace {

void wipe(std::string& value) noexcept {
  volatile char* bytes = value.empty() ? nullptr : &value[0];
  for (std::size_t index = 0; bytes && index < value.size(); ++index) bytes[index] = 0;
  value.clear();
}

void wipe_buffer(rc_buffer_t& buffer) noexcept {
  for (rc_buffer_chunk_t* chunk = &buffer.chunk; chunk; chunk = chunk->next) {
    volatile std::uint8_t* cursor = chunk->start;
    for (std::uint8_t* end = chunk->end; cursor && end && cursor < end; ++cursor) *cursor = 0;
  }
}

struct RequestDeleter {
  void operator()(rc_api_request_t* request) const noexcept {
    if (!request) return;
    wipe_buffer(request->buffer);
    rc_api_destroy_request(request);
    delete request;
  }
};

struct ParsedResponse {
  rc_api_fetch_game_sets_response_t value{};
  bool initialized = false;
  ~ParsedResponse() {
    if (initialized) {
      wipe_buffer(value.response.buffer);
      rc_api_destroy_fetch_game_sets_response(&value);
    }
  }
};

bool decode_component(std::string_view input, std::string& output) {
  const auto hex = [](char character, unsigned char& value) noexcept {
    if (character >= '0' && character <= '9') value = static_cast<unsigned char>(character - '0');
    else if (character >= 'a' && character <= 'f') value = static_cast<unsigned char>(character - 'a' + 10);
    else if (character >= 'A' && character <= 'F') value = static_cast<unsigned char>(character - 'A' + 10);
    else return false;
    return true;
  };
  for (std::size_t index = 0; index < input.size(); ++index) {
    if (input[index] == '+') {
      output.push_back(' ');
    } else if (input[index] == '%') {
      unsigned char high = 0;
      unsigned char low = 0;
      if (input.size() - index < 3 || !hex(input[index + 1], high) ||
          !hex(input[index + 2], low))
        return false;
      const char value = static_cast<char>((high << 4) | low);
      if (value == '\0') return false;
      output.push_back(value);
      index += 2;
    } else {
      if (input[index] == '\0') return false;
      output.push_back(input[index]);
    }
  }
  return true;
}

struct FormField {
  std::string key;
  std::string value;
  ~FormField() {
    wipe(key);
    wipe(value);
  }
};

bool exact_fetch_form(std::string_view post_data) {
  if (post_data.empty() || post_data.size() > 64U * 1024U || post_data.back() == '&') return false;
  std::array<FormField, 4> fields{};
  std::size_t count = 0;
  std::size_t cursor = 0;
  while (cursor < post_data.size()) {
    const std::size_t end = post_data.find('&', cursor);
    const std::string_view field =
        post_data.substr(cursor, end == std::string_view::npos ? post_data.size() - cursor : end - cursor);
    const std::size_t equals = field.find('=');
    if (count == fields.size() || field.empty() || equals == std::string_view::npos ||
        equals == 0 || field.find('=', equals + 1) != std::string_view::npos ||
        !decode_component(field.substr(0, equals), fields[count].key) ||
        !decode_component(field.substr(equals + 1), fields[count].value) ||
        fields[count].key.empty())
      return false;
    ++count;
    if (end == std::string_view::npos) break;
    cursor = end + 1;
  }
  return count == fields.size() && fields[0].key == "r" && fields[0].value == "achievementsets" &&
         fields[1].key == "u" && !fields[1].value.empty() && fields[2].key == "t" &&
         !fields[2].value.empty() && fields[3].key == "g" && fields[3].value == "3934";
}

bool set_type(std::uint8_t source, CatalogSetType& output) noexcept {
  switch (source) {
    case RC_ACHIEVEMENT_SET_TYPE_CORE: output = CatalogSetType::Core; return true;
    case RC_ACHIEVEMENT_SET_TYPE_BONUS: output = CatalogSetType::Bonus; return true;
    case RC_ACHIEVEMENT_SET_TYPE_SPECIALTY: output = CatalogSetType::Specialty; return true;
    case RC_ACHIEVEMENT_SET_TYPE_EXCLUSIVE: output = CatalogSetType::Exclusive; return true;
    default: return false;
  }
}

bool category(std::uint32_t source, CatalogAchievementCategory& output) noexcept {
  switch (source) {
    case RC_ACHIEVEMENT_CATEGORY_CORE: output = CatalogAchievementCategory::Core; return true;
    case RC_ACHIEVEMENT_CATEGORY_UNOFFICIAL: output = CatalogAchievementCategory::Unofficial; return true;
    default: return false;
  }
}

bool achievement_type(std::uint32_t source, CatalogAchievementType& output) noexcept {
  switch (source) {
    case RC_ACHIEVEMENT_TYPE_STANDARD: output = CatalogAchievementType::Standard; return true;
    case RC_ACHIEVEMENT_TYPE_MISSABLE: output = CatalogAchievementType::Missable; return true;
    case RC_ACHIEVEMENT_TYPE_PROGRESSION: output = CatalogAchievementType::Progression; return true;
    case RC_ACHIEVEMENT_TYPE_WIN: output = CatalogAchievementType::Win; return true;
    default: return false;
  }
}

std::string copy_string(const char* source) {
  return source ? std::string(source) : std::string();
}

CatalogProtocolResult copy_snapshot(const rc_api_fetch_game_sets_response_t& source,
                                    CatalogSnapshot& output) {
  CatalogSnapshot copied;
  copied.game_id = source.id;
  copied.console_id = source.console_id;
  copied.session_game_id = source.session_game_id;
  copied.title = copy_string(source.title);
  copied.image_name = copy_string(source.image_name);
  copied.image_url = copy_string(source.image_url);
  copied.rich_presence = copy_string(source.rich_presence_script);
  copied.sets.reserve(source.num_sets);
  for (std::uint32_t set_index = 0; set_index < source.num_sets; ++set_index) {
    const rc_api_achievement_set_definition_t& source_set = source.sets[set_index];
    CatalogSet set;
    if (!set_type(source_set.type, set.type)) return CatalogProtocolResult::InvalidResponse;
    set.id = source_set.id;
    set.game_id = source_set.game_id;
    set.title = copy_string(source_set.title);
    set.image_name = copy_string(source_set.image_name);
    set.image_url = copy_string(source_set.image_url);
    set.achievements.reserve(source_set.num_achievements);
    for (std::uint32_t index = 0; index < source_set.num_achievements; ++index) {
      const rc_api_achievement_definition_t& source_achievement = source_set.achievements[index];
      CatalogAchievement achievement;
      if (!category(source_achievement.category, achievement.category) ||
          !achievement_type(source_achievement.type, achievement.type) ||
          source_achievement.updated < 0)
        return CatalogProtocolResult::InvalidResponse;
      achievement.id = source_achievement.id;
      achievement.points = source_achievement.points;
      achievement.server_updated = static_cast<std::int64_t>(source_achievement.updated);
      achievement.title = copy_string(source_achievement.title);
      achievement.description = copy_string(source_achievement.description);
      achievement.definition = copy_string(source_achievement.definition);
      achievement.definition_digest = sha256(achievement.definition.data(), achievement.definition.size());
      achievement.badge_name = copy_string(source_achievement.badge_name);
      achievement.badge_url = copy_string(source_achievement.badge_url);
      achievement.badge_locked_url = copy_string(source_achievement.badge_locked_url);
      set.achievements.push_back(std::move(achievement));
    }
    set.leaderboards.reserve(source_set.num_leaderboards);
    for (std::uint32_t index = 0; index < source_set.num_leaderboards; ++index) {
      const rc_api_leaderboard_definition_t& source_leaderboard = source_set.leaderboards[index];
      CatalogLeaderboard leaderboard;
      leaderboard.id = source_leaderboard.id;
      leaderboard.format = source_leaderboard.format;
      leaderboard.lower_is_better = source_leaderboard.lower_is_better != 0;
      leaderboard.hidden = source_leaderboard.hidden != 0;
      leaderboard.title = copy_string(source_leaderboard.title);
      leaderboard.description = copy_string(source_leaderboard.description);
      leaderboard.definition = copy_string(source_leaderboard.definition);
      set.leaderboards.push_back(std::move(leaderboard));
    }
    copied.sets.push_back(std::move(set));
  }
  const CatalogStateResult validation = CatalogState::validate(copied);
  if (validation == CatalogStateResult::InvalidArgument) return CatalogProtocolResult::SnapshotInvalid;
  if (validation == CatalogStateResult::TooLarge) return CatalogProtocolResult::SnapshotTooLarge;
  if (validation != CatalogStateResult::Ok) return CatalogProtocolResult::AllocationFailure;
  using std::swap;
  swap(output, copied);
  return CatalogProtocolResult::Ok;
}

}  // namespace

CatalogRequest::~CatalogRequest() {
  wipe(url);
  wipe(content_type);
  wipe(post_data);
}

bool valid_fetch_game_sets_post_data(std::string_view post_data) noexcept {
  try {
    return exact_fetch_form(post_data);
  } catch (...) {
    return false;
  }
}

CatalogProtocolResult build_fetch_game_sets_request(CatalogAccountView account,
                                                    CatalogRequest& request) noexcept {
  if (account.username.empty() || account.api_token.empty() || !request.url.empty() ||
      !request.content_type.empty() || !request.post_data.empty())
    return CatalogProtocolResult::InvalidArgument;
  try {
    std::string username(account.username);
    std::string token(account.api_token);
    const rc_api_fetch_game_sets_request_t parameters{
        username.c_str(), token.c_str(), kCatalogGameId, nullptr};
    auto raw = std::unique_ptr<rc_api_request_t, RequestDeleter>(new (std::nothrow) rc_api_request_t{});
    if (!raw) {
      wipe(username);
      wipe(token);
      return CatalogProtocolResult::AllocationFailure;
    }
    const int result = rc_api_init_fetch_game_sets_request(raw.get(), &parameters);
    wipe(username);
    wipe(token);
    if (result != RC_OK) return CatalogProtocolResult::RequestBuildFailed;
    request.url = raw->url ? raw->url : "";
    request.content_type = raw->content_type ? raw->content_type : "";
    request.post_data = raw->post_data ? raw->post_data : "";
    if (request.url != "https://retroachievements.org/dorequest.php" ||
        request.content_type != "application/x-www-form-urlencoded" ||
        !valid_fetch_game_sets_post_data(request.post_data)) {
      wipe(request.url);
      wipe(request.content_type);
      wipe(request.post_data);
      return CatalogProtocolResult::InvalidRequest;
    }
    return CatalogProtocolResult::Ok;
  } catch (const std::bad_alloc&) {
    wipe(request.url);
    wipe(request.content_type);
    wipe(request.post_data);
    return CatalogProtocolResult::AllocationFailure;
  } catch (...) {
    wipe(request.url);
    wipe(request.content_type);
    wipe(request.post_data);
    return CatalogProtocolResult::RequestBuildFailed;
  }
}

CatalogProtocolResult parse_fetch_game_sets_response(int http_status, std::string_view body,
                                                     CatalogSnapshot& snapshot) noexcept {
  if (http_status < 200 || http_status >= 300 || body.empty() ||
      body.size() > kMaxCatalogResponseBytes || !valid_raw_catalog_enums(body))
    return CatalogProtocolResult::InvalidResponse;
  try {
    std::string response_body(body);
    struct ResponseWiper {
      std::string& value;
      ~ResponseWiper() { wipe(value); }
    } response_wiper{response_body};
    ParsedResponse parsed;
    parsed.initialized = true;
    const rc_api_server_response_t server_response{
        response_body.data(), response_body.size(), http_status};
    if (rc_api_process_fetch_game_sets_server_response(&parsed.value, &server_response) != RC_OK ||
        parsed.value.response.succeeded == 0)
      return CatalogProtocolResult::InvalidResponse;
    return copy_snapshot(parsed.value, snapshot);
  } catch (const std::bad_alloc&) {
    return CatalogProtocolResult::AllocationFailure;
  } catch (...) {
    return CatalogProtocolResult::InvalidResponse;
  }
}

}  // namespace dusk::ra::core::protocol
