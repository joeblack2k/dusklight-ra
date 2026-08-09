#include "catalog.hpp"

#include "protocol/raw_catalog_enums.hpp"
#include "sha256.hpp"
#include "user_agent.hpp"

#include <curl/curl.h>

extern "C" {
#include "rhash/md5.h"
#include "rc_api_common.h"
#include "rc_api_runtime.h"
#include "rc_api_user.h"
}

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <limits>
#include <set>
#include <stdexcept>
#include <string_view>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace dusk::ra_catalog {
namespace {

constexpr size_t kMaxCredentialBytes = 16 * 1024;
constexpr size_t kMaxResponseBytes = 1024 * 1024;
constexpr size_t kMaxRequestBytes = 64 * 1024;
constexpr const char* kOfficialUrl = "https://retroachievements.org/dorequest.php";
constexpr const char* kWebApiCatalogPrefix =
    "https://retroachievements.org/API/API_GetGameExtended.php?y=";
constexpr const char* kWebApiCatalogSuffix = "&i=3934&f=3";
#ifdef DUSK_RA_CATALOG_TESTING
size_t g_cleanup_events_for_test = 0;
bool g_cleanup_buffers_zeroized_for_test = true;
int g_install_failure_after_for_test = -1;
CredentialReadHookForTest g_credential_read_hook_for_test = nullptr;
#endif

[[noreturn]] void fail(const char* category) {
  throw std::runtime_error(category);
}

struct StringWiper {
  std::string& value;
  ~StringWiper() { wipe(value); }
};

void wipe_rc_buffer(rc_buffer_t& buffer) {
  for (rc_buffer_chunk_t* chunk = &buffer.chunk; chunk; chunk = chunk->next) {
    volatile uint8_t* cursor = chunk->start;
    for (uint8_t* end = chunk->write; cursor && end && cursor < end; ++cursor)
      *cursor = 0;
  }
}

#ifdef DUSK_RA_CATALOG_TESTING
bool rc_buffer_is_zeroized(const rc_buffer_t& buffer) {
  for (const rc_buffer_chunk_t* chunk = &buffer.chunk; chunk; chunk = chunk->next)
    for (const uint8_t* cursor = chunk->start; cursor && chunk->write && cursor < chunk->write; ++cursor)
      if (*cursor)
        return false;
  return true;
}

void observe_rc_buffer_cleanup(const rc_buffer_t& buffer) {
  g_cleanup_buffers_zeroized_for_test &= rc_buffer_is_zeroized(buffer);
  ++g_cleanup_events_for_test;
}
#endif

struct SecureRequest {
  rc_api_request_t value {};
  bool initialized = false;
  ~SecureRequest() {
    if (initialized) {
      wipe_rc_buffer(value.buffer);
#ifdef DUSK_RA_CATALOG_TESTING
      observe_rc_buffer_cleanup(value.buffer);
#endif
      rc_api_destroy_request(&value);
    }
  }
};

struct SecureLoginResponse {
  rc_api_login_response_t value {};
  bool initialized = false;
  ~SecureLoginResponse() {
    if (initialized) {
      wipe_rc_buffer(value.response.buffer);
#ifdef DUSK_RA_CATALOG_TESTING
      observe_rc_buffer_cleanup(value.response.buffer);
#endif
      rc_api_destroy_login_response(&value);
    }
  }
};

struct SecureFetchResponse {
  rc_api_fetch_game_sets_response_t value {};
  bool initialized = false;
  ~SecureFetchResponse() {
    if (initialized) {
      wipe_rc_buffer(value.response.buffer);
#ifdef DUSK_RA_CATALOG_TESTING
      observe_rc_buffer_cleanup(value.response.buffer);
#endif
      rc_api_destroy_fetch_game_sets_response(&value);
    }
  }
};

struct SecureJsonResponse {
  rc_api_response_t value {};
  SecureJsonResponse() { rc_buffer_init(&value.buffer); }
  ~SecureJsonResponse() {
    wipe_rc_buffer(value.buffer);
#ifdef DUSK_RA_CATALOG_TESTING
    observe_rc_buffer_cleanup(value.buffer);
#endif
    rc_buffer_destroy(&value.buffer);
  }
};

bool ascii_space(unsigned char value) {
  return value == ' ' || (value >= '\t' && value <= '\r');
}

std::string_view trim_view(std::string_view value) {
  size_t start = 0;
  while (start < value.size() && ascii_space(static_cast<unsigned char>(value[start])))
    ++start;
  size_t end = value.size();
  while (end > start && ascii_space(static_cast<unsigned char>(value[end - 1])))
    --end;
  return value.substr(start, end - start);
}

bool ascii_case_starts_with(std::string_view value, std::string_view label) {
  if (value.size() < label.size())
    return false;
  for (size_t index = 0; index < label.size(); ++index)
    if (std::tolower(static_cast<unsigned char>(value[index])) !=
        std::tolower(static_cast<unsigned char>(label[index])))
      return false;
  return true;
}

bool valid_utf8(std::string_view value) {
  for (size_t index = 0; index < value.size();) {
    const unsigned char first = static_cast<unsigned char>(value[index]);
    if (first < 0x80) {
      if (first == 0)
        return false;
      ++index;
      continue;
    }
    size_t count = 0;
    uint32_t codepoint = 0;
    if (first >= 0xC2 && first <= 0xDF) {
      count = 2;
      codepoint = first & 0x1F;
    } else if (first >= 0xE0 && first <= 0xEF) {
      count = 3;
      codepoint = first & 0x0F;
    } else if (first >= 0xF0 && first <= 0xF4) {
      count = 4;
      codepoint = first & 0x07;
    } else {
      return false;
    }
    if (index + count > value.size())
      return false;
    for (size_t offset = 1; offset < count; ++offset) {
      const unsigned char next = static_cast<unsigned char>(value[index + offset]);
      if ((next & 0xC0) != 0x80)
        return false;
      codepoint = (codepoint << 6) | (next & 0x3F);
    }
    if ((count == 3 && codepoint < 0x800) || (count == 4 && codepoint < 0x10000) ||
        (codepoint >= 0xD800 && codepoint <= 0xDFFF) || codepoint > 0x10FFFF)
      return false;
    index += count;
  }
  return true;
}

bool valid_web_api_key(std::string_view value) {
  return value.size() == 32 &&
         std::all_of(value.begin(), value.end(), [](unsigned char character) {
           return std::isalnum(character) != 0;
         });
}

bool same_credential_metadata(const struct stat& first, const struct stat& second) {
  return second.st_dev == first.st_dev && second.st_ino == first.st_ino &&
         second.st_uid == first.st_uid && second.st_mode == first.st_mode &&
         second.st_nlink == first.st_nlink && second.st_size == first.st_size &&
         second.st_mtimespec.tv_sec == first.st_mtimespec.tv_sec &&
         second.st_mtimespec.tv_nsec == first.st_mtimespec.tv_nsec &&
         second.st_ctimespec.tv_sec == first.st_ctimespec.tv_sec &&
         second.st_ctimespec.tv_nsec == first.st_ctimespec.tv_nsec;
}

std::string read_secure_file(const std::filesystem::path& path) {
  const int descriptor = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (descriptor < 0)
    fail("credential");
  struct stat metadata {};
  if (fstat(descriptor, &metadata) != 0 || !S_ISREG(metadata.st_mode) ||
      metadata.st_uid != getuid() || (metadata.st_mode & 07777) != 0600 ||
      metadata.st_nlink != 1 || metadata.st_size < 0 ||
      static_cast<uintmax_t>(metadata.st_size) > kMaxCredentialBytes) {
    close(descriptor);
    fail("credential");
  }
  std::string value(static_cast<size_t>(metadata.st_size), '\0');
  size_t offset = 0;
  while (offset < value.size()) {
    const ssize_t received = read(descriptor, value.data() + offset, value.size() - offset);
    if (received <= 0) {
      wipe(value);
      close(descriptor);
      fail("credential");
    }
    offset += static_cast<size_t>(received);
  }
#ifdef DUSK_RA_CATALOG_TESTING
  if (g_credential_read_hook_for_test)
    g_credential_read_hook_for_test(descriptor);
#endif
  char extra;
  struct stat final_metadata {};
  if (read(descriptor, &extra, 1) != 0 || fstat(descriptor, &final_metadata) != 0 ||
      !same_credential_metadata(metadata, final_metadata)) {
    wipe(value);
    close(descriptor);
    fail("credential");
  }
  close(descriptor);
  return value;
}

std::string optional_string(const char* value) {
  return value ? value : "";
}

std::string category_name(uint32_t value) {
  if (value == RC_ACHIEVEMENT_CATEGORY_CORE)
    return "core";
  if (value == RC_ACHIEVEMENT_CATEGORY_UNOFFICIAL)
    return "unofficial";
  return "unknown";
}

std::string achievement_type_name(uint32_t value) {
  switch (value) {
    case RC_ACHIEVEMENT_TYPE_STANDARD: return "standard";
    case RC_ACHIEVEMENT_TYPE_MISSABLE: return "missable";
    case RC_ACHIEVEMENT_TYPE_PROGRESSION: return "progression";
    case RC_ACHIEVEMENT_TYPE_WIN: return "win";
    default: return "unknown";
  }
}

std::string definition_identity_hex(const std::string& definition) {
  if (definition.rfind("md5:", 0) == 0) {
    const std::string_view digest(definition.data() + 4, definition.size() - 4);
    if (digest.size() != 32 ||
        !std::all_of(digest.begin(), digest.end(), [](unsigned char character) {
          return (character >= '0' && character <= '9') ||
                 (character >= 'a' && character <= 'f');
        }))
      fail("catalog");
    return sha256_hex(std::string(digest));
  }
  if (definition.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
    fail("catalog");
  md5_state_t state;
  md5_byte_t digest[16];
  md5_init(&state);
  md5_append(&state, reinterpret_cast<const md5_byte_t*>(definition.data()),
             static_cast<int>(definition.size()));
  md5_finish(&state, digest);
  static constexpr char kHex[] = "0123456789abcdef";
  std::string encoded(32, '\0');
  for (size_t index = 0; index < sizeof(digest); ++index) {
    encoded[index * 2] = kHex[digest[index] >> 4];
    encoded[index * 2 + 1] = kHex[digest[index] & 0x0f];
  }
  return sha256_hex(encoded);
}

std::string set_type_name(uint8_t value) {
  switch (value) {
    case RC_ACHIEVEMENT_SET_TYPE_CORE: return "core";
    case RC_ACHIEVEMENT_SET_TYPE_BONUS: return "bonus";
    case RC_ACHIEVEMENT_SET_TYPE_SPECIALTY: return "specialty";
    case RC_ACHIEVEMENT_SET_TYPE_EXCLUSIVE: return "exclusive";
    default: return "unknown";
  }
}

int set_type_order(const std::string& type) {
  if (type == "core") return 0;
  if (type == "bonus") return 1;
  if (type == "specialty") return 2;
  if (type == "exclusive") return 3;
  return 4;
}

void erase_c_string(const char* value) {
  volatile char* cursor = value ? const_cast<char*>(value) : nullptr;
  for (size_t index = 0; cursor && cursor[index]; ++index)
    cursor[index] = 0;
}

bool hex_value(char character, unsigned char& value) {
  if (character >= '0' && character <= '9') value = static_cast<unsigned char>(character - '0');
  else if (character >= 'a' && character <= 'f') value = static_cast<unsigned char>(character - 'a' + 10);
  else if (character >= 'A' && character <= 'F') value = static_cast<unsigned char>(character - 'A' + 10);
  else return false;
  return true;
}

bool decode_form_component(std::string_view encoded, std::string& decoded) {
  for (size_t index = 0; index < encoded.size(); ++index) {
    const char character = encoded[index];
    if (character == '+') {
      decoded.push_back(' ');
    } else if (character == '%') {
      unsigned char high = 0;
      unsigned char low = 0;
      if (index + 2 >= encoded.size() || !hex_value(encoded[index + 1], high) ||
          !hex_value(encoded[index + 2], low))
        return false;
      const char value = static_cast<char>((high << 4) | low);
      if (!value)
        return false;
      decoded.push_back(value);
      index += 2;
    } else {
      decoded.push_back(character);
    }
  }
  return true;
}

struct FormField {
  std::string key;
  std::string value;
  ~FormField() { wipe(value); }
};

bool valid_form_body(const std::string& body) {
  if (body.empty() || body.size() > kMaxRequestBytes)
    return false;
  std::vector<FormField> fields;
  size_t start = 0;
  while (start < body.size()) {
    const size_t end = body.find('&', start);
    const size_t length = (end == std::string::npos ? body.size() : end) - start;
    const std::string_view part(body.data() + start, length);
    const size_t separator = part.find('=');
    if (part.empty() || separator == std::string::npos || part.find('=', separator + 1) != std::string::npos)
      return false;
    FormField field;
    if (!decode_form_component(part.substr(0, separator), field.key) ||
        !decode_form_component(part.substr(separator + 1), field.value) || field.key.empty())
      return false;
    fields.push_back(std::move(field));
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
  std::set<std::string> keys;
  for (const FormField& field : fields)
    if (!keys.insert(field.key).second)
      return false;
  const auto value_for = [&fields](const char* key) -> const std::string* {
    for (const FormField& field : fields)
      if (field.key == key)
        return &field.value;
    return nullptr;
  };
  const std::string* operation = value_for("r");
  const std::string* username = value_for("u");
  if (!operation || !username || username->empty())
    return false;
  if (*operation == "login2") {
    const std::string* password = value_for("p");
    const std::string* token = value_for("t");
    return fields.size() == 3 && ((password && !password->empty()) != (token && !token->empty()));
  }
  if (*operation == "achievementsets") {
    const std::string* token = value_for("t");
    const std::string* game = value_for("g");
    return fields.size() == 4 && token && !token->empty() && game && *game == "3934";
  }
  return false;
}

#ifdef DUSK_RA_CATALOG_TESTING
RequestShape copy_request(const SecureRequest& request) {
  return {optional_string(request.value.url), optional_string(request.value.content_type),
          optional_string(request.value.post_data)};
}
#endif

void json_string(std::string& output, const std::string& value) {
  output.push_back('"');
  static constexpr char kHex[] = "0123456789abcdef";
  for (unsigned char character : value) {
    switch (character) {
      case '"': output += "\\\""; break;
      case '\\': output += "\\\\"; break;
      case '\b': output += "\\b"; break;
      case '\f': output += "\\f"; break;
      case '\n': output += "\\n"; break;
      case '\r': output += "\\r"; break;
      case '\t': output += "\\t"; break;
      default:
        if (character < 0x20) {
          output += "\\u00";
          output.push_back(kHex[character >> 4]);
          output.push_back(kHex[character & 0x0F]);
        } else {
          output.push_back(static_cast<char>(character));
        }
    }
  }
  output.push_back('"');
}

void json_key(std::string& output, const char* key) {
  json_string(output, key);
  output += ": ";
}

std::string markdown_escape(const std::string& value) {
  std::string escaped;
  for (char character : value) {
    if (character == '\\' || character == '`' || character == '*' || character == '_' ||
        character == '[' || character == ']' || character == '|')
      escaped.push_back('\\');
    if (character == '\r')
      continue;
    escaped.push_back(character == '\n' ? ' ' : character);
  }
  return escaped;
}

size_t curl_write(char* data, size_t size, size_t count, void* userdata) {
  auto& response = *static_cast<std::string*>(userdata);
  if (size != 0 && count > kMaxResponseBytes / size)
    return 0;
  const size_t bytes = size * count;
  if (response.size() > kMaxResponseBytes - bytes)
    return 0;
  response.append(data, bytes);
  return bytes;
}

void sort_catalog(Catalog& catalog);

Catalog copied_catalog(const rc_api_fetch_game_sets_response_t& response) {
  Catalog catalog;
  catalog.game_id = response.id;
  catalog.console_id = response.console_id;
  catalog.session_game_id = response.session_game_id;
  catalog.title = optional_string(response.title);
  catalog.image_name = optional_string(response.image_name);
  catalog.image_url = optional_string(response.image_url);
  catalog.rich_presence_script = optional_string(response.rich_presence_script);
  for (uint32_t set_index = 0; set_index < response.num_sets; ++set_index) {
    const auto& source_set = response.sets[set_index];
    AchievementSet set;
    set.id = source_set.id;
    set.game_id = source_set.game_id;
    set.type = set_type_name(source_set.type);
    set.title = optional_string(source_set.title);
    set.image_name = optional_string(source_set.image_name);
    set.image_url = optional_string(source_set.image_url);
    for (uint32_t achievement_index = 0; achievement_index < source_set.num_achievements;
         ++achievement_index) {
      const auto& source = source_set.achievements[achievement_index];
      Achievement achievement;
      achievement.id = source.id;
      achievement.points = source.points;
      achievement.category = category_name(source.category);
      achievement.title = optional_string(source.title);
      achievement.description = optional_string(source.description);
      achievement.achievement_type = achievement_type_name(source.type);
      achievement.definition = optional_string(source.definition);
      achievement.definition_sha256 = definition_identity_hex(achievement.definition);
      achievement.server_updated = static_cast<int64_t>(source.updated);
      achievement.badge_name = optional_string(source.badge_name);
      achievement.badge_url = optional_string(source.badge_url);
      achievement.badge_locked_url = optional_string(source.badge_locked_url);
      set.achievements.push_back(std::move(achievement));
    }
    for (uint32_t leaderboard_index = 0; leaderboard_index < source_set.num_leaderboards;
         ++leaderboard_index) {
      const auto& source = source_set.leaderboards[leaderboard_index];
      set.leaderboards.push_back({source.id, optional_string(source.title),
                                  optional_string(source.description),
                                  optional_string(source.definition), source.format,
                                  source.lower_is_better != 0, source.hidden != 0});
    }
    catalog.sets.push_back(std::move(set));
  }
  sort_catalog(catalog);
  return catalog;
}

std::string required_json_string(rc_api_response_t& response, const rc_json_field_t& field,
                                 const char* name) {
  const char* value = nullptr;
  if (!rc_json_get_required_string(&value, &response, &field, name) || !value)
    fail("response");
  return value;
}

std::string media_url(const std::string& path) {
  if (path.rfind("/Images/", 0) != 0)
    fail("response");
  return "https://media.retroachievements.org" + path;
}

std::string filename(const std::string& path) {
  const size_t separator = path.find_last_of('/');
  if (separator == std::string::npos || separator + 1 == path.size())
    fail("response");
  return path.substr(separator + 1);
}

std::string public_achievement_type(const rc_json_field_t& field) {
  if (!field.value_start || *field.value_start == 'n' || rc_json_field_string_matches(&field, ""))
    return "standard";
  if (rc_json_field_string_matches(&field, "missable"))
    return "missable";
  if (rc_json_field_string_matches(&field, "progression"))
    return "progression";
  if (rc_json_field_string_matches(&field, "win_condition"))
    return "win";
  fail("response");
}

void sort_catalog(Catalog& catalog) {
  std::sort(catalog.sets.begin(), catalog.sets.end(), [](const AchievementSet& left,
                                                         const AchievementSet& right) {
    const int left_order = set_type_order(left.type);
    const int right_order = set_type_order(right.type);
    return left_order == right_order ? left.id < right.id : left_order < right_order;
  });
  for (auto& set : catalog.sets) {
    std::sort(set.achievements.begin(), set.achievements.end(),
              [](const Achievement& left, const Achievement& right) { return left.id < right.id; });
    std::sort(set.leaderboards.begin(), set.leaderboards.end(),
              [](const Leaderboard& left, const Leaderboard& right) { return left.id < right.id; });
  }
}

std::string make_patch(const std::string& old_value, const std::string& new_value) {
  if (old_value == new_value)
    return "";
  std::string patch = "--- a/generated/ra-game-3934.json\n+++ b/generated/ra-game-3934.json\n";
  const auto line_count = [](const std::string& value) {
    return value.empty() ? size_t{0} : static_cast<size_t>(std::count(value.begin(), value.end(), '\n')) +
        (value.back() == '\n' ? 0 : 1);
  };
  const size_t old_lines = line_count(old_value);
  const size_t new_lines = line_count(new_value);
  patch += "@@ -" + std::to_string(old_lines ? 1 : 0) + "," + std::to_string(old_lines) +
           " +" + std::to_string(new_lines ? 1 : 0) + "," + std::to_string(new_lines) + " @@\n";
  const auto append_lines = [&patch](char prefix, const std::string& value) {
    size_t start = 0;
    while (start < value.size()) {
      const size_t end = value.find('\n', start);
      patch.push_back(prefix);
      patch += value.substr(start, end - start);
      patch.push_back('\n');
      if (end == std::string::npos) {
        patch += "\\ No newline at end of file\n";
        break;
      }
      start = end + 1;
    }
  };
  append_lines('-', old_value);
  append_lines('+', new_value);
  return patch;
}

std::string shell_quote(const std::string& value) {
  std::string quoted = "'";
  for (char character : value)
    quoted += character == '\'' ? "'\\''" : std::string(1, character);
  return quoted + "'";
}

std::string head_catalog(const std::filesystem::path& root) {
  const std::string command = "git -C " + shell_quote(root.string()) +
                              " show HEAD:generated/ra-game-3934.json 2>/dev/null";
  FILE* stream = popen(command.c_str(), "r");
  if (!stream)
    fail("output");
  std::string result;
  std::array<char, 4096> buffer {};
  size_t count = 0;
  while ((count = fread(buffer.data(), 1, buffer.size(), stream)) != 0)
    result.append(buffer.data(), count);
  const int status = pclose(stream);
  if (status == 0)
    return result;
  wipe(result);
  return "";
}

struct DirectoryIdentity {
  dev_t device;
  ino_t inode;
};

bool same_directory(const struct stat& metadata, const DirectoryIdentity& identity) {
  return S_ISDIR(metadata.st_mode) && metadata.st_uid == getuid() &&
         metadata.st_dev == identity.device && metadata.st_ino == identity.inode;
}

bool close_checked(int& descriptor) {
  if (descriptor < 0)
    return true;
  const int result = close(descriptor);
  descriptor = -1;
  return result == 0;
}

int open_owned_directory(const std::filesystem::path& path, DirectoryIdentity* identity = nullptr) {
  const int descriptor = open(path.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  struct stat metadata {};
  if (descriptor < 0 || fstat(descriptor, &metadata) != 0 || !S_ISDIR(metadata.st_mode) ||
      metadata.st_uid != getuid()) {
    if (descriptor >= 0)
      close(descriptor);
    return -1;
  }
  if (identity)
    *identity = {metadata.st_dev, metadata.st_ino};
  return descriptor;
}

int open_owned_directory_at(int parent, const char* name, DirectoryIdentity* identity = nullptr) {
  const int descriptor = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  struct stat metadata {};
  if (descriptor < 0 || fstat(descriptor, &metadata) != 0 || !S_ISDIR(metadata.st_mode) ||
      metadata.st_uid != getuid()) {
    if (descriptor >= 0)
      close(descriptor);
    return -1;
  }
  if (identity)
    *identity = {metadata.st_dev, metadata.st_ino};
  return descriptor;
}

bool directory_path_is_stable(const std::filesystem::path& root, const DirectoryIdentity& root_identity,
                              int root_descriptor, const DirectoryIdentity& generated_identity,
                              const char* staging_name, const DirectoryIdentity& staging_identity) {
  int reopened_root = open_owned_directory(root);
  if (reopened_root < 0)
    return false;
  struct stat root_metadata {};
  bool valid = fstat(reopened_root, &root_metadata) == 0 &&
               same_directory(root_metadata, root_identity);
  int reopened_generated = valid ? open_owned_directory_at(reopened_root, "generated") : -1;
  struct stat generated_metadata {};
  valid = valid && reopened_generated >= 0 && fstat(reopened_generated, &generated_metadata) == 0 &&
          same_directory(generated_metadata, generated_identity);
  struct stat staging_metadata {};
  valid = valid &&
          fstatat(root_descriptor, "generated", &generated_metadata, AT_SYMLINK_NOFOLLOW) == 0 &&
          same_directory(generated_metadata, generated_identity) &&
          fstatat(reopened_generated, staging_name, &staging_metadata, AT_SYMLINK_NOFOLLOW) == 0 &&
          same_directory(staging_metadata, staging_identity);
  const bool generated_closed = close_checked(reopened_generated);
  const bool root_closed = close_checked(reopened_root);
  return valid && generated_closed && root_closed;
}

bool safe_regular_or_absent_at(int directory, const char* name) {
  struct stat metadata {};
  if (fstatat(directory, name, &metadata, AT_SYMLINK_NOFOLLOW) != 0)
    return errno == ENOENT;
  return S_ISREG(metadata.st_mode) && metadata.st_uid == getuid() && metadata.st_nlink == 1;
}

void write_staged_file(int directory, const char* name, const std::string& value) {
  int descriptor = openat(directory, name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
  if (descriptor < 0)
    fail("output");
  size_t offset = 0;
  while (offset < value.size()) {
    const ssize_t written = write(descriptor, value.data() + offset, value.size() - offset);
    if (written <= 0) {
      close_checked(descriptor);
      fail("output");
    }
    offset += static_cast<size_t>(written);
  }
  if (fsync(descriptor) != 0) {
    close_checked(descriptor);
    fail("output");
  }
  if (!close_checked(descriptor))
    fail("output");
}

bool run_secret_scanner(const std::filesystem::path& root) {
  const std::filesystem::path scanner = root / "scripts/check-no-secrets.sh";
  struct stat metadata {};
  if (lstat(scanner.c_str(), &metadata) != 0 || !S_ISREG(metadata.st_mode) ||
      S_ISLNK(metadata.st_mode) || metadata.st_uid != getuid())
    return false;
  const pid_t child = fork();
  if (child < 0)
    return false;
  if (child == 0) {
    const int null_descriptor = open("/dev/null", O_WRONLY | O_NOFOLLOW | O_CLOEXEC);
    if (null_descriptor < 0 || dup2(null_descriptor, STDOUT_FILENO) < 0 ||
        dup2(null_descriptor, STDERR_FILENO) < 0 ||
        (null_descriptor > STDERR_FILENO && close(null_descriptor) != 0))
      _exit(127);
    if (chdir(root.c_str()) != 0)
      _exit(127);
    execl(scanner.c_str(), scanner.c_str(), "--generated", static_cast<char*>(nullptr));
    _exit(127);
  }
  int status = 0;
  return waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

void install_outputs(const Catalog& catalog, const std::filesystem::path& root) {
  validate_catalog(catalog);
  const std::string json = render_catalog_json(catalog);
  const std::string markdown = render_catalog_markdown(catalog);
  const std::string yaml = render_mapping_stubs_yaml(catalog);
  const std::string patch = make_patch(head_catalog(root), json);

  int root_descriptor = -1;
  int generated_descriptor = -1;
  int staging_descriptor = -1;
  DirectoryIdentity root_identity {};
  DirectoryIdentity generated_identity {};
  DirectoryIdentity staging_identity {};
  std::string staging_name;
  struct Output {
    const char* name;
    const std::string* content;
    std::string backup;
    bool had_previous = false;
    bool installed = false;
  };
  std::array<Output, 4> outputs {{
    {"ra-game-3934.json", &json, "old-ra-game-3934.json"},
    {"achievement-catalog.md", &markdown, "old-achievement-catalog.md"},
    {"core-mapping-stubs.yaml", &yaml, "old-core-mapping-stubs.yaml"},
    {"catalog-diff.patch", &patch, "old-catalog-diff.patch"},
  }};
  const auto cleanup_staging = [&]() {
    bool clean = true;
    if (staging_descriptor >= 0) {
      for (const Output& output : outputs) {
        if (unlinkat(staging_descriptor, output.name, 0) != 0 && errno != ENOENT)
          clean = false;
        if (unlinkat(staging_descriptor, output.backup.c_str(), 0) != 0 && errno != ENOENT)
          clean = false;
      }
      clean &= close_checked(staging_descriptor);
    }
    if (!staging_name.empty() && generated_descriptor >= 0 &&
        unlinkat(generated_descriptor, staging_name.c_str(), AT_REMOVEDIR) != 0)
      clean = false;
    clean &= close_checked(generated_descriptor);
    clean &= close_checked(root_descriptor);
    return clean;
  };
  const auto rollback = [&]() {
    bool restored = true;
    for (auto iterator = outputs.rbegin(); iterator != outputs.rend(); ++iterator) {
      if (iterator->installed && unlinkat(generated_descriptor, iterator->name, 0) != 0)
        restored = false;
      if (iterator->had_previous &&
          renameat(staging_descriptor, iterator->backup.c_str(), generated_descriptor, iterator->name) != 0)
        restored = false;
    }
    const bool cleaned = cleanup_staging();
    return restored && cleaned;
  };
  try {
    root_descriptor = open_owned_directory(root, &root_identity);
    if (root_descriptor < 0)
      fail("output");
    generated_descriptor = open_owned_directory_at(root_descriptor, "generated", &generated_identity);
    if (generated_descriptor < 0 && errno == ENOENT && mkdirat(root_descriptor, "generated", 0755) == 0)
      generated_descriptor = open_owned_directory_at(root_descriptor, "generated", &generated_identity);
    if (generated_descriptor < 0)
      fail("output");
    for (int attempt = 0; attempt < 32 && staging_descriptor < 0; ++attempt) {
      std::array<unsigned char, 12> random {};
      arc4random_buf(random.data(), random.size());
      static constexpr char kHex[] = "0123456789abcdef";
      staging_name = ".ra-catalog.";
      for (unsigned char byte : random) {
        staging_name.push_back(kHex[byte >> 4]);
        staging_name.push_back(kHex[byte & 0x0F]);
      }
      if (mkdirat(generated_descriptor, staging_name.c_str(), 0700) == 0)
        staging_descriptor = open_owned_directory_at(generated_descriptor, staging_name.c_str(), &staging_identity);
      else if (errno != EEXIST)
        fail("output");
    }
    if (staging_descriptor < 0)
      fail("output");
    for (const Output& output : outputs) {
      if (!safe_regular_or_absent_at(generated_descriptor, output.name))
        fail("output");
      write_staged_file(staging_descriptor, output.name, *output.content);
    }
    if (!directory_path_is_stable(root, root_identity, root_descriptor, generated_identity,
                                  staging_name.c_str(), staging_identity) ||
        !run_secret_scanner(root) ||
        !directory_path_is_stable(root, root_identity, root_descriptor, generated_identity,
                                  staging_name.c_str(), staging_identity)) {
      const bool clean = cleanup_staging();
      if (!clean)
        fail("output-cleanup");
      fail("output");
    }
    for (Output& output : outputs) {
      struct stat metadata {};
      if (fstatat(generated_descriptor, output.name, &metadata, AT_SYMLINK_NOFOLLOW) == 0) {
        if (!safe_regular_or_absent_at(generated_descriptor, output.name) ||
            renameat(generated_descriptor, output.name, staging_descriptor, output.backup.c_str()) != 0) {
          const bool clean = rollback();
          if (!clean)
            fail("output-cleanup");
          fail("output");
        }
        output.had_previous = true;
      } else if (errno != ENOENT) {
        const bool clean = rollback();
        if (!clean)
          fail("output-cleanup");
        fail("output");
      }
    }
    int successful_renames = 0;
    for (Output& output : outputs) {
#ifdef DUSK_RA_CATALOG_TESTING
      if (g_install_failure_after_for_test == successful_renames) {
        const bool clean = rollback();
        if (!clean)
          fail("output-cleanup");
        fail("output");
      }
#endif
      if (!safe_regular_or_absent_at(staging_descriptor, output.name) ||
          fchmodat(staging_descriptor, output.name, 0644, 0) != 0 ||
          renameat(staging_descriptor, output.name, generated_descriptor, output.name) != 0) {
        const bool clean = rollback();
        if (!clean)
          fail("output-cleanup");
        fail("output");
      }
      output.installed = true;
      ++successful_renames;
    }
    const bool clean = cleanup_staging();
    if (!clean)
      fail("output-cleanup");
  } catch (...) {
    if (staging_descriptor >= 0 || generated_descriptor >= 0 || root_descriptor >= 0) {
      const bool clean = cleanup_staging();
      if (!clean)
        fail("output-cleanup");
    }
    throw;
  }
}

Catalog fetch_catalog(const std::string& username, std::string& token, HttpTransport& transport) {
  rc_api_fetch_game_sets_request_t parameters {};
  parameters.username = username.c_str();
  parameters.api_token = token.c_str();
  parameters.game_id = kGameId;
  SecureRequest request;
  request.initialized = true;
  if (rc_api_init_fetch_game_sets_request(&request.value, &parameters) != RC_OK)
    fail("request");
  std::string url = optional_string(request.value.url);
  std::string content_type = optional_string(request.value.content_type);
  std::string post = optional_string(request.value.post_data);
  StringWiper wipe_post {post};
  HttpResponse response = transport.post(url, content_type, post);
  rc_api_server_response_t server_response {response.body.data(), response.body.size(),
                                            static_cast<int>(response.status)};
  if (!dusk::ra::core::protocol::valid_raw_catalog_enums(response.body))
    fail("response");
  SecureFetchResponse parsed;
  parsed.initialized = true;
  const int result = rc_api_process_fetch_game_sets_server_response(&parsed.value, &server_response);
  wipe(response.body);
  if (result != RC_OK || !parsed.value.response.succeeded)
    fail("response");
  Catalog catalog = copied_catalog(parsed.value);
  validate_catalog(catalog);
  return catalog;
}

struct Auth {
  std::string username;
  std::string token;
  ~Auth() {
    wipe(username);
    wipe(token);
  }
  Auth() = default;
  Auth(const Auth&) = delete;
  Auth& operator=(const Auth&) = delete;
  Auth(Auth&&) noexcept = default;
  Auth& operator=(Auth&&) noexcept = default;
};

Auth login(Credentials credentials, HttpTransport& transport) {
  rc_api_login_request_t parameters {};
  parameters.username = credentials.username.c_str();
  parameters.password = credentials.password.empty() ? nullptr : credentials.password.c_str();
  SecureRequest request;
  request.initialized = true;
  if (rc_api_init_login_request(&request.value, &parameters) != RC_OK)
    fail("request");
  std::string url = optional_string(request.value.url);
  std::string content_type = optional_string(request.value.content_type);
  std::string post = optional_string(request.value.post_data);
  StringWiper wipe_post {post};
  HttpResponse response = transport.post(url, content_type, post);
  wipe(credentials.password);
  rc_api_server_response_t server_response {response.body.data(), response.body.size(),
                                            static_cast<int>(response.status)};
  SecureLoginResponse parsed;
  parsed.initialized = true;
  const int result = rc_api_process_login_server_response(&parsed.value, &server_response);
  wipe(response.body);
  if (result != RC_OK || !parsed.value.response.succeeded || !parsed.value.api_token ||
      !parsed.value.username || !parsed.value.username[0])
    fail("response");
  Auth auth;
  auth.username = parsed.value.username;
  auth.token = parsed.value.api_token;
  if (auth.username.empty() || auth.token.empty())
    fail("response");
  return auth;
}

}  // namespace

void wipe(std::string& value) {
  volatile char* cursor = value.empty() ? nullptr : value.data();
  for (size_t index = 0; cursor && index < value.size(); ++index)
    cursor[index] = 0;
  value.clear();
}

Credentials::~Credentials() {
  wipe(username);
  wipe(password);
  wipe(web_api_key);
}

HttpResponse::~HttpResponse() {
  wipe(body);
}

FixedCredentialSource::FixedCredentialSource(std::filesystem::path path) : path_(std::move(path)) {}

Credentials FixedCredentialSource::read() {
  std::string raw = read_secure_file(path_);
  struct WipeOnExit {
    std::string& value;
    ~WipeOnExit() { wipe(value); }
  } wipe_raw {raw};
  if (!valid_utf8(raw)) {
    fail("credential");
  }
  std::string_view source(raw);
  if (source.size() >= 3 && static_cast<unsigned char>(source[0]) == 0xEF &&
      static_cast<unsigned char>(source[1]) == 0xBB && static_cast<unsigned char>(source[2]) == 0xBF)
    source.remove_prefix(3);
  Credentials credentials;
  size_t offset = 0;
  while (offset <= source.size()) {
    const size_t end = source.find('\n', offset);
    const std::string_view line = trim_view(source.substr(offset, end - offset));
    if (!line.empty() && line[0] != '#') {
      constexpr std::string_view kUserLabel = "retroachievements user:";
      constexpr std::string_view kPassLabel = "pass:";
      constexpr std::string_view kApiTokenLabel = "web api key:";
      if (ascii_case_starts_with(line, kUserLabel)) {
        if (!credentials.username.empty())
          fail("credential");
        const std::string_view value = trim_view(line.substr(kUserLabel.size()));
        credentials.username.assign(value.data(), value.size());
        if (credentials.username.empty())
          fail("credential");
      } else if (ascii_case_starts_with(line, kPassLabel)) {
        if (!credentials.password.empty())
          fail("credential");
        const std::string_view value = trim_view(line.substr(kPassLabel.size()));
        credentials.password.assign(value.data(), value.size());
        if (credentials.password.empty())
          fail("credential");
      } else if (ascii_case_starts_with(line, kApiTokenLabel)) {
        if (!credentials.web_api_key.empty())
          fail("credential");
        const std::string_view value = trim_view(line.substr(kApiTokenLabel.size()));
        credentials.web_api_key.assign(value.data(), value.size());
        if (!valid_web_api_key(credentials.web_api_key))
          fail("credential");
      } else {
        fail("credential");
      }
    }
    if (end == std::string::npos)
      break;
    offset = end + 1;
  }
  if (credentials.username.empty() ||
      (credentials.password.empty() == credentials.web_api_key.empty()))
    fail("credential");
  return credentials;
}

HttpResponse NativeCurlTransport::get(const std::string& url) {
  const std::string_view value(url);
  if (value.rfind(kWebApiCatalogPrefix, 0) != 0 ||
      value.size() != std::strlen(kWebApiCatalogPrefix) + 32 +
                          std::strlen(kWebApiCatalogSuffix) ||
      value.substr(value.size() - std::strlen(kWebApiCatalogSuffix)) != kWebApiCatalogSuffix ||
      !valid_web_api_key(value.substr(std::strlen(kWebApiCatalogPrefix), 32)))
    fail("transport");
  struct CurlHandle {
    CURL* value = curl_easy_init();
    ~CurlHandle() {
      if (value)
        curl_easy_cleanup(value);
    }
  } curl;
  struct CurlHeaders {
    curl_slist* value = nullptr;
    ~CurlHeaders() { curl_slist_free_all(value); }
  } headers;
  if (!curl.value)
    fail("transport");
  const std::string user_agent_header =
      std::string("User-Agent: ") + dusk::ra::core::kRaUserAgent;
  headers.value = curl_slist_append(headers.value, user_agent_header.c_str());
  if (!headers.value)
    fail("transport");
  HttpResponse response;
  const bool setup_failed =
      curl_easy_setopt(curl.value, CURLOPT_URL, url.c_str()) ||
      curl_easy_setopt(curl.value, CURLOPT_HTTPGET, 1L) ||
      curl_easy_setopt(curl.value, CURLOPT_HTTPHEADER, headers.value) ||
      curl_easy_setopt(curl.value, CURLOPT_PROTOCOLS_STR, "https") ||
      curl_easy_setopt(curl.value, CURLOPT_SSL_VERIFYPEER, 1L) ||
      curl_easy_setopt(curl.value, CURLOPT_SSL_VERIFYHOST, 2L) ||
      curl_easy_setopt(curl.value, CURLOPT_FOLLOWLOCATION, 0L) ||
      curl_easy_setopt(curl.value, CURLOPT_VERBOSE, 0L) ||
      curl_easy_setopt(curl.value, CURLOPT_PROXY, "") ||
      curl_easy_setopt(curl.value, CURLOPT_NOPROXY, "*") ||
      curl_easy_setopt(curl.value, CURLOPT_NETRC, CURL_NETRC_IGNORED) ||
      curl_easy_setopt(curl.value, CURLOPT_CONNECTTIMEOUT, 10L) ||
      curl_easy_setopt(curl.value, CURLOPT_TIMEOUT, 30L) ||
      curl_easy_setopt(curl.value, CURLOPT_WRITEFUNCTION, curl_write) ||
      curl_easy_setopt(curl.value, CURLOPT_WRITEDATA, &response.body);
  if (setup_failed || curl_easy_perform(curl.value) != CURLE_OK ||
      curl_easy_getinfo(curl.value, CURLINFO_RESPONSE_CODE, &response.status) != CURLE_OK) {
    wipe(response.body);
    fail("transport");
  }
  return response;
}

HttpResponse NativeCurlTransport::post(const std::string& url, const std::string& content_type,
                                       const std::string& body) {
  if (url != kOfficialUrl || content_type != "application/x-www-form-urlencoded" ||
      !valid_form_body(body))
    fail("transport");
  struct CurlHandle {
    CURL* value = curl_easy_init();
    ~CurlHandle() {
      if (value)
        curl_easy_cleanup(value);
    }
  } curl;
  struct CurlHeaders {
    curl_slist* value = nullptr;
    ~CurlHeaders() { curl_slist_free_all(value); }
    bool append(const char* header) {
      curl_slist* appended = curl_slist_append(value, header);
      if (!appended)
        return false;
      value = appended;
      return true;
    }
  } headers;
  if (!curl.value)
    fail("transport");
  HttpResponse response;
  if (!headers.append("Content-Type: application/x-www-form-urlencoded"))
    fail("transport");
  const std::string user_agent_header =
      std::string("User-Agent: ") + dusk::ra::core::kRaUserAgent;
  if (!headers.append(user_agent_header.c_str()))
    fail("transport");
  const bool setup_failed =
      curl_easy_setopt(curl.value, CURLOPT_URL, url.c_str()) ||
      curl_easy_setopt(curl.value, CURLOPT_POST, 1L) ||
      curl_easy_setopt(curl.value, CURLOPT_POSTFIELDS, body.data()) ||
      curl_easy_setopt(curl.value, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size())) ||
      curl_easy_setopt(curl.value, CURLOPT_HTTPHEADER, headers.value) ||
      curl_easy_setopt(curl.value, CURLOPT_PROTOCOLS_STR, "https") ||
      curl_easy_setopt(curl.value, CURLOPT_SSL_VERIFYPEER, 1L) ||
      curl_easy_setopt(curl.value, CURLOPT_SSL_VERIFYHOST, 2L) ||
      curl_easy_setopt(curl.value, CURLOPT_FOLLOWLOCATION, 0L) ||
      curl_easy_setopt(curl.value, CURLOPT_VERBOSE, 0L) ||
      curl_easy_setopt(curl.value, CURLOPT_PROXY, "") ||
      curl_easy_setopt(curl.value, CURLOPT_NOPROXY, "*") ||
      curl_easy_setopt(curl.value, CURLOPT_NETRC, CURL_NETRC_IGNORED) ||
      curl_easy_setopt(curl.value, CURLOPT_CONNECTTIMEOUT, 10L) ||
      curl_easy_setopt(curl.value, CURLOPT_TIMEOUT, 30L) ||
      curl_easy_setopt(curl.value, CURLOPT_WRITEFUNCTION, curl_write) ||
      curl_easy_setopt(curl.value, CURLOPT_WRITEDATA, &response.body);
  if (setup_failed || curl_easy_perform(curl.value) != CURLE_OK ||
      curl_easy_getinfo(curl.value, CURLINFO_RESPONSE_CODE, &response.status) != CURLE_OK) {
    wipe(response.body);
    fail("transport");
  }
  return response;
}

#ifdef DUSK_RA_CATALOG_TESTING
RequestShape build_login_request_for_test(const std::string& username,
                                          const std::string& password,
                                          const std::string& api_token) {
  rc_api_login_request_t parameters {};
  parameters.username = username.c_str();
  parameters.password = password.empty() ? nullptr : password.c_str();
  parameters.api_token = api_token.empty() ? nullptr : api_token.c_str();
  SecureRequest request;
  request.initialized = true;
  if (rc_api_init_login_request(&request.value, &parameters) != RC_OK)
    fail("request");
  return copy_request(request);
}

RequestShape build_fetch_game_sets_request_for_test(const std::string& username,
                                                    const std::string& token) {
  rc_api_fetch_game_sets_request_t parameters {};
  parameters.username = username.c_str();
  parameters.api_token = token.c_str();
  parameters.game_id = kGameId;
  SecureRequest request;
  request.initialized = true;
  if (rc_api_init_fetch_game_sets_request(&request.value, &parameters) != RC_OK)
    fail("request");
  return copy_request(request);
}
#endif

bool valid_catalog_form_body(const std::string& body) {
  return valid_form_body(body);
}

std::string sha256_hex(const std::string& value) {
  return dusk::ra::core::sha256_hex(value.data(), value.size());
}

Catalog parse_catalog_response(const std::string& body, long http_status) {
  if (!dusk::ra::core::protocol::valid_raw_catalog_enums(body))
    fail("response");
  rc_api_server_response_t server_response {body.data(), body.size(), static_cast<int>(http_status)};
  SecureFetchResponse parsed;
  parsed.initialized = true;
  const int result = rc_api_process_fetch_game_sets_server_response(&parsed.value, &server_response);
  if (result != RC_OK || !parsed.value.response.succeeded)
    fail("response");
  Catalog catalog = copied_catalog(parsed.value);
  validate_catalog(catalog);
  return catalog;
}

Catalog parse_web_api_catalog_response(const std::string& body, long http_status) {
  rc_json_field_t fields[] = {
      RC_JSON_NEW_FIELD("Success"), RC_JSON_NEW_FIELD("Error"), RC_JSON_NEW_FIELD("Code"),
      RC_JSON_NEW_FIELD("ID"), RC_JSON_NEW_FIELD("Title"), RC_JSON_NEW_FIELD("ConsoleID"),
      RC_JSON_NEW_FIELD("ImageIcon"), RC_JSON_NEW_FIELD("Achievements"),
  };
  SecureJsonResponse parsed;
  rc_api_server_response_t server_response {
      body.data(), body.size(), static_cast<int>(http_status)};
  if (rc_json_parse_server_response(&parsed.value, &server_response, fields,
                                    sizeof(fields) / sizeof(fields[0])) != RC_OK ||
      !parsed.value.succeeded)
    fail("response");
  Catalog catalog;
  if (!rc_json_get_required_unum(&catalog.game_id, &parsed.value, &fields[3], "ID") ||
      !rc_json_get_required_unum(&catalog.console_id, &parsed.value, &fields[5], "ConsoleID"))
    fail("response");
  catalog.session_game_id = catalog.game_id;
  catalog.title = required_json_string(parsed.value, fields[4], "Title");
  const std::string image_path = required_json_string(parsed.value, fields[6], "ImageIcon");
  catalog.image_name = filename(image_path);
  catalog.image_url = media_url(image_path);

  AchievementSet core;
  core.id = catalog.game_id;
  core.game_id = catalog.game_id;
  core.type = "core";
  core.title = catalog.title;
  core.image_name = catalog.image_name;
  core.image_url = catalog.image_url;
  if (!fields[7].value_start || !fields[7].value_end || *fields[7].value_start != '{')
    fail("response");
  rc_json_iterator_t iterator {fields[7].value_start, fields[7].value_end};
  rc_json_field_t entry {};
  while (rc_json_get_next_object_field(&iterator, &entry)) {
    rc_json_field_t achievement_fields[] = {
        RC_JSON_NEW_FIELD("ID"), RC_JSON_NEW_FIELD("Title"),
        RC_JSON_NEW_FIELD("Description"), RC_JSON_NEW_FIELD("Points"),
        RC_JSON_NEW_FIELD("MemAddr"), RC_JSON_NEW_FIELD("BadgeName"),
        RC_JSON_NEW_FIELD("DateModified"), RC_JSON_NEW_FIELD("type"),
    };
    rc_json_iterator_t achievement_iterator {entry.value_start, entry.value_end};
    if (!rc_json_get_array_entry_object(
            achievement_fields, sizeof(achievement_fields) / sizeof(achievement_fields[0]),
            &achievement_iterator))
      fail("response");
    Achievement achievement;
    if (!rc_json_get_required_unum(&achievement.id, &parsed.value, &achievement_fields[0], "ID") ||
        !rc_json_get_required_unum(&achievement.points, &parsed.value, &achievement_fields[3],
                                   "Points"))
      fail("response");
    uint32_t entry_id = 0;
    const auto id_result =
        std::from_chars(entry.name, entry.name + entry.name_len, entry_id);
    if (id_result.ec != std::errc {} || id_result.ptr != entry.name + entry.name_len ||
        entry_id != achievement.id)
      fail("response");
    achievement.category = "core";
    achievement.title =
        required_json_string(parsed.value, achievement_fields[1], "Title");
    achievement.description =
        required_json_string(parsed.value, achievement_fields[2], "Description");
    achievement.definition =
        "md5:" + required_json_string(parsed.value, achievement_fields[4], "MemAddr");
    achievement.definition_sha256 = definition_identity_hex(achievement.definition);
    achievement.badge_name =
        required_json_string(parsed.value, achievement_fields[5], "BadgeName");
    achievement.achievement_type = public_achievement_type(achievement_fields[7]);
    time_t updated = 0;
    if (!rc_json_get_required_datetime(
            &updated, &parsed.value, &achievement_fields[6], "DateModified"))
      fail("response");
    achievement.server_updated = static_cast<int64_t>(updated);
    achievement.badge_url = "https://media.retroachievements.org/Badge/" +
                            achievement.badge_name + ".png";
    achievement.badge_locked_url = "https://media.retroachievements.org/Badge/" +
                                   achievement.badge_name + "_lock.png";
    core.achievements.push_back(std::move(achievement));
  }
  catalog.sets.push_back(std::move(core));
  sort_catalog(catalog);
  validate_catalog(catalog);
  return catalog;
}

void validate_catalog(const Catalog& catalog) {
  if (catalog.game_id != kGameId || catalog.console_id != kGameCubeConsoleId)
    fail("catalog");
  uint32_t core_sets = 0;
  std::set<uint32_t> set_ids;
  std::set<uint32_t> item_ids;
  const AchievementSet* core = nullptr;
  for (const auto& set : catalog.sets) {
    if (!set.id || !set_ids.insert(set.id).second ||
        (set.type != "core" && set.type != "bonus" && set.type != "specialty" && set.type != "exclusive"))
      fail("catalog");
    if (set.type == "core") {
      ++core_sets;
      core = &set;
    }
    for (const auto& achievement : set.achievements) {
      if (!achievement.id || !item_ids.insert(achievement.id).second ||
          (achievement.category != "core" && achievement.category != "unofficial") ||
          (achievement.achievement_type != "standard" && achievement.achievement_type != "missable" &&
           achievement.achievement_type != "progression" && achievement.achievement_type != "win") ||
          achievement.definition_sha256 != definition_identity_hex(achievement.definition))
        fail("catalog");
    }
    for (const auto& leaderboard : set.leaderboards)
      if (!leaderboard.id || !item_ids.insert(leaderboard.id).second)
        fail("catalog");
  }
  if (core_sets != 1 || !core || core->game_id != kGameId || core->achievements.empty())
    fail("catalog");
}

std::string render_catalog_json(const Catalog& catalog) {
  validate_catalog(catalog);
  std::string output = "{\n  ";
  json_key(output, "schema"); json_string(output, "dusk.ra-game-catalog.v1");
  output += ",\n  "; json_key(output, "game");
  output += "{\n    "; json_key(output, "game_id"); output += std::to_string(catalog.game_id);
  output += ",\n    "; json_key(output, "console_id"); output += std::to_string(catalog.console_id);
  output += ",\n    "; json_key(output, "session_game_id"); output += std::to_string(catalog.session_game_id);
  output += ",\n    "; json_key(output, "title"); json_string(output, catalog.title);
  output += ",\n    "; json_key(output, "image_name"); json_string(output, catalog.image_name);
  output += ",\n    "; json_key(output, "image_url"); json_string(output, catalog.image_url);
  output += ",\n    "; json_key(output, "rich_presence_script"); json_string(output, catalog.rich_presence_script);
  output += "\n  },\n  "; json_key(output, "sets"); output += "[";
  for (size_t set_index = 0; set_index < catalog.sets.size(); ++set_index) {
    const auto& set = catalog.sets[set_index];
    output += set_index ? ",\n    {\n      " : "\n    {\n      ";
    json_key(output, "set_id"); output += std::to_string(set.id);
    output += ",\n      "; json_key(output, "game_id"); output += std::to_string(set.game_id);
    output += ",\n      "; json_key(output, "set_type"); json_string(output, set.type);
    output += ",\n      "; json_key(output, "title"); json_string(output, set.title);
    output += ",\n      "; json_key(output, "image_name"); json_string(output, set.image_name);
    output += ",\n      "; json_key(output, "image_url"); json_string(output, set.image_url);
    output += ",\n      "; json_key(output, "achievements"); output += "[";
    for (size_t item_index = 0; item_index < set.achievements.size(); ++item_index) {
      const auto& item = set.achievements[item_index];
      output += item_index ? ",\n        {\n          " : "\n        {\n          ";
      json_key(output, "achievement_id"); output += std::to_string(item.id);
      output += ",\n          "; json_key(output, "set_id"); output += std::to_string(set.id);
      output += ",\n          "; json_key(output, "set_type"); json_string(output, set.type);
      output += ",\n          "; json_key(output, "category"); json_string(output, item.category);
      output += ",\n          "; json_key(output, "title"); json_string(output, item.title);
      output += ",\n          "; json_key(output, "description"); json_string(output, item.description);
      output += ",\n          "; json_key(output, "points"); output += std::to_string(item.points);
      output += ",\n          "; json_key(output, "achievement_type"); json_string(output, item.achievement_type);
      output += ",\n          "; json_key(output, "definition"); json_string(output, item.definition);
      output += ",\n          "; json_key(output, "definition_sha256"); json_string(output, item.definition_sha256);
      output += ",\n          "; json_key(output, "server_updated"); output += std::to_string(item.server_updated);
      output += ",\n          "; json_key(output, "badge_name"); json_string(output, item.badge_name);
      output += ",\n          "; json_key(output, "badge_url"); json_string(output, item.badge_url);
      output += ",\n          "; json_key(output, "badge_locked_url"); json_string(output, item.badge_locked_url);
      output += "\n        }";
    }
    output += "\n      ],\n      "; json_key(output, "leaderboards"); output += "[";
    for (size_t item_index = 0; item_index < set.leaderboards.size(); ++item_index) {
      const auto& item = set.leaderboards[item_index];
      output += item_index ? ",\n        {\n          " : "\n        {\n          ";
      json_key(output, "leaderboard_id"); output += std::to_string(item.id);
      output += ",\n          "; json_key(output, "set_id"); output += std::to_string(set.id);
      output += ",\n          "; json_key(output, "set_type"); json_string(output, set.type);
      output += ",\n          "; json_key(output, "title"); json_string(output, item.title);
      output += ",\n          "; json_key(output, "description"); json_string(output, item.description);
      output += ",\n          "; json_key(output, "definition"); json_string(output, item.definition);
      output += ",\n          "; json_key(output, "format"); output += std::to_string(item.format);
      output += ",\n          "; json_key(output, "lower_is_better"); output += item.lower_is_better ? "true" : "false";
      output += ",\n          "; json_key(output, "hidden"); output += item.hidden ? "true" : "false";
      output += ",\n          "; json_key(output, "submit_status"); json_string(output, "submit-out-of-scope");
      output += "\n        }";
    }
    output += "\n      ]\n    }";
  }
  output += "\n  ]\n}\n";
  return output;
}

std::string render_catalog_markdown(const Catalog& catalog) {
  validate_catalog(catalog);
  std::string output = "# RetroAchievements Catalog\n\n";
  output += "Game: " + markdown_escape(catalog.title) + " (" + std::to_string(catalog.game_id) + ")\n\n";
  for (const auto& set : catalog.sets) {
    output += "## " + markdown_escape(set.title) + " (" + set.type + ", " + std::to_string(set.id) + ")\n\n";
    output += "### Achievements\n\n| ID | Category | Title | Description | Points | Definition SHA-256 |\n| --- | --- | --- | --- | --- | --- |\n";
    for (const auto& achievement : set.achievements)
      output += "| " + std::to_string(achievement.id) + " | " + achievement.category + " | " +
                markdown_escape(achievement.title) + " | " + markdown_escape(achievement.description) +
                " | " + std::to_string(achievement.points) + " | " + achievement.definition_sha256 + " |\n";
    output += "\n### Leaderboards\n\n";
    output += "Leaderboard submission is out of scope.\n\n| ID | Title | Description | Format | Lower | Hidden |\n| --- | --- | --- | --- | --- | --- |\n";
    for (const auto& leaderboard : set.leaderboards)
      output += "| " + std::to_string(leaderboard.id) + " | " + markdown_escape(leaderboard.title) +
                " | " + markdown_escape(leaderboard.description) + " | " +
                std::to_string(leaderboard.format) + " | " +
                (leaderboard.lower_is_better ? "true" : "false") + " | " +
                (leaderboard.hidden ? "true" : "false") + " |\n";
    output += "\n";
  }
  return output;
}

std::string render_mapping_stubs_yaml(const Catalog& catalog) {
  validate_catalog(catalog);
  const AchievementSet* core = nullptr;
  for (const auto& set : catalog.sets)
    if (set.type == "core")
      core = &set;
  std::string output;
  for (const auto& achievement : core->achievements) {
    if (achievement.category != "core")
      continue;
    output += "- schema: 1\n";
    output += "  achievement_id: " + std::to_string(achievement.id) + "\n";
    output += "  expected_definition_sha256: \"" + achievement.definition_sha256 + "\"\n";
    output += "  detector_id: null\n";
    output += "  status: unmapped\n";
    output += "  category: null\n";
    output += "  allow_on_load: false\n";
    output += "  activation:\n";
    output += "    game_id: 3934\n";
    output += "    game_hashes:\n";
    output += "      - \"" + std::string(kGameHash) + "\"\n";
    output += "  predicate: null\n";
    output += "  evidence: null\n";
    output += "  validation:\n";
    output += "    positive_traces: []\n";
    output += "    negative_traces: []\n";
    output += "    device_cases: []\n";
  }
  return output;
}

void sync_catalog(CredentialSource& credential_source, HttpTransport& transport,
                  const std::filesystem::path& project_root) {
  Catalog catalog;
  Credentials credentials = credential_source.read();
  if (!credentials.web_api_key.empty()) {
    std::string url = std::string(kWebApiCatalogPrefix) + credentials.web_api_key +
                      kWebApiCatalogSuffix;
    StringWiper wipe_url {url};
    wipe(credentials.web_api_key);
    HttpResponse response = transport.get(url);
    catalog = parse_web_api_catalog_response(response.body, response.status);
    wipe(response.body);
  } else {
    Auth auth = login(std::move(credentials), transport);
    catalog = fetch_catalog(auth.username, auth.token, transport);
  }
  install_outputs(catalog, project_root);
}

#ifdef DUSK_RA_CATALOG_TESTING
void set_install_failure_after_for_test(int successful_renames) {
  g_install_failure_after_for_test = successful_renames;
}

size_t cleanup_events_for_test() {
  return g_cleanup_events_for_test;
}

void reset_cleanup_events_for_test() {
  g_cleanup_events_for_test = 0;
  g_cleanup_buffers_zeroized_for_test = true;
}

bool cleanup_buffers_were_zeroized_for_test() {
  return g_cleanup_buffers_zeroized_for_test;
}

void set_credential_read_hook_for_test(CredentialReadHookForTest hook) {
  g_credential_read_hook_for_test = hook;
}
#endif

}  // namespace dusk::ra_catalog
