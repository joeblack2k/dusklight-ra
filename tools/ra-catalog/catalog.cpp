#include "catalog.hpp"

#include <CommonCrypto/CommonDigest.h>
#include <curl/curl.h>

extern "C" {
#include "rc_api_runtime.h"
#include "rc_api_user.h"
}

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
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
constexpr const char* kUserAgent = "Dusk-ra-catalog/1.0";
size_t g_cleanup_events_for_test = 0;
int g_install_failure_after_for_test = -1;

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

struct SecureRequest {
  rc_api_request_t value {};
  bool initialized = false;
  ~SecureRequest() {
    if (initialized) {
      wipe_rc_buffer(value.buffer);
      rc_api_destroy_request(&value);
      ++g_cleanup_events_for_test;
    }
  }
};

struct SecureLoginResponse {
  rc_api_login_response_t value {};
  bool initialized = false;
  ~SecureLoginResponse() {
    if (initialized) {
      wipe_rc_buffer(value.response.buffer);
      rc_api_destroy_login_response(&value);
      ++g_cleanup_events_for_test;
    }
  }
};

struct SecureFetchResponse {
  rc_api_fetch_game_sets_response_t value {};
  bool initialized = false;
  ~SecureFetchResponse() {
    if (initialized) {
      wipe_rc_buffer(value.response.buffer);
      rc_api_destroy_fetch_game_sets_response(&value);
      ++g_cleanup_events_for_test;
    }
  }
};

bool ascii_space(unsigned char value) {
  return value == ' ' || (value >= '\t' && value <= '\r');
}

std::string trim(std::string value) {
  size_t start = 0;
  while (start < value.size() && ascii_space(static_cast<unsigned char>(value[start])))
    ++start;
  size_t end = value.size();
  while (end > start && ascii_space(static_cast<unsigned char>(value[end - 1])))
    --end;
  return value.substr(start, end - start);
}

std::string lower_ascii(std::string value) {
  for (char& character : value)
    character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
  return value;
}

bool valid_utf8(const std::string& value) {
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
  char extra;
  struct stat final_metadata {};
  if (read(descriptor, &extra, 1) != 0 || fstat(descriptor, &final_metadata) != 0 ||
      final_metadata.st_dev != metadata.st_dev || final_metadata.st_ino != metadata.st_ino ||
      final_metadata.st_uid != metadata.st_uid || final_metadata.st_mode != metadata.st_mode ||
      final_metadata.st_nlink != 1 || final_metadata.st_size != metadata.st_size) {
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

RequestShape copy_request(const SecureRequest& request) {
  return {optional_string(request.value.url), optional_string(request.value.content_type),
          optional_string(request.value.post_data)};
}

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
      achievement.definition_sha256 = sha256_hex(achievement.definition);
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

void skip_json_space(const std::string& input, size_t& offset) {
  while (offset < input.size() && ascii_space(static_cast<unsigned char>(input[offset])))
    ++offset;
}

bool parse_json_string(const std::string& input, size_t& offset, std::string& value) {
  if (offset >= input.size() || input[offset++] != '"')
    return false;
  while (offset < input.size()) {
    const char character = input[offset++];
    if (character == '"')
      return true;
    if (static_cast<unsigned char>(character) < 0x20)
      return false;
    if (character != '\\') {
      value.push_back(character);
      continue;
    }
    if (offset >= input.size())
      return false;
    const char escaped = input[offset++];
    if (escaped == 'u') {
      if (offset + 4 > input.size())
        return false;
      for (size_t index = 0; index < 4; ++index) {
        unsigned char ignored = 0;
        if (!hex_value(input[offset + index], ignored))
          return false;
      }
      offset += 4;
      value.push_back('?');
    } else if (escaped == '"' || escaped == '\\' || escaped == '/' || escaped == 'b' ||
               escaped == 'f' || escaped == 'n' || escaped == 'r' || escaped == 't') {
      value.push_back(escaped == 'n' ? '\n' : escaped == 'r' ? '\r' : escaped == 't' ? '\t' : escaped);
    } else {
      return false;
    }
  }
  return false;
}

bool parse_json_uint(const std::string& input, size_t& offset, uint32_t& value) {
  const size_t start = offset;
  uint64_t result = 0;
  while (offset < input.size() && input[offset] >= '0' && input[offset] <= '9') {
    result = result * 10 + static_cast<uint64_t>(input[offset++] - '0');
    if (result > UINT32_MAX)
      return false;
  }
  if (start == offset)
    return false;
  value = static_cast<uint32_t>(result);
  return true;
}

bool validate_raw_enum_value(const std::string& input, size_t& offset);

bool validate_raw_enum_object(const std::string& input, size_t& offset) {
  if (offset >= input.size() || input[offset++] != '{')
    return false;
  bool has_set = false;
  bool has_flags = false;
  bool has_type = false;
  uint32_t flags = 0;
  std::string type;
  skip_json_space(input, offset);
  while (offset < input.size() && input[offset] != '}') {
    std::string key;
    if (!parse_json_string(input, offset, key))
      return false;
    skip_json_space(input, offset);
    if (offset >= input.size() || input[offset++] != ':')
      return false;
    skip_json_space(input, offset);
    if (key == "AchievementSetId") {
      uint32_t ignored = 0;
      if (!parse_json_uint(input, offset, ignored))
        return false;
      has_set = true;
    } else if (key == "Flags") {
      if (!parse_json_uint(input, offset, flags))
        return false;
      has_flags = true;
    } else if (key == "Type") {
      if (!parse_json_string(input, offset, type))
        return false;
      has_type = true;
    } else if (!validate_raw_enum_value(input, offset)) {
      return false;
    }
    skip_json_space(input, offset);
    if (offset < input.size() && input[offset] == ',') {
      ++offset;
      skip_json_space(input, offset);
    } else {
      break;
    }
  }
  if (offset >= input.size() || input[offset++] != '}')
    return false;
  if (has_set)
    return has_type && (type == "core" || type == "bonus" || type == "specialty" || type == "exclusive");
  if (has_flags)
    return (flags == RC_ACHIEVEMENT_CATEGORY_CORE || flags == RC_ACHIEVEMENT_CATEGORY_UNOFFICIAL) &&
           (!has_type || type.empty() || type == "progression" || type == "missable" ||
            type == "win_condition");
  return true;
}

bool validate_raw_enum_value(const std::string& input, size_t& offset) {
  skip_json_space(input, offset);
  if (offset >= input.size())
    return false;
  if (input[offset] == '{')
    return validate_raw_enum_object(input, offset);
  if (input[offset] == '[') {
    ++offset;
    skip_json_space(input, offset);
    while (offset < input.size() && input[offset] != ']') {
      if (!validate_raw_enum_value(input, offset))
        return false;
      skip_json_space(input, offset);
      if (offset < input.size() && input[offset] == ',') {
        ++offset;
        skip_json_space(input, offset);
      } else {
        break;
      }
    }
    return offset < input.size() && input[offset++] == ']';
  }
  if (input[offset] == '"') {
    std::string ignored;
    return parse_json_string(input, offset, ignored);
  }
  const size_t start = offset;
  while (offset < input.size() && input[offset] != ',' && input[offset] != '}' && input[offset] != ']' &&
         !ascii_space(static_cast<unsigned char>(input[offset])))
    ++offset;
  return start != offset;
}

bool valid_raw_catalog_enums(const std::string& input) {
  size_t offset = 0;
  if (!validate_raw_enum_value(input, offset))
    return false;
  skip_json_space(input, offset);
  return offset == input.size();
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

bool safe_directory(const std::filesystem::path& path, bool create_if_missing) {
  struct stat metadata {};
  if (lstat(path.c_str(), &metadata) != 0) {
    if (errno != ENOENT || !create_if_missing || mkdir(path.c_str(), 0755) != 0 ||
        lstat(path.c_str(), &metadata) != 0)
      return false;
  }
  return S_ISDIR(metadata.st_mode) && !S_ISLNK(metadata.st_mode) && metadata.st_uid == getuid();
}

bool safe_regular_or_absent(const std::filesystem::path& path) {
  struct stat metadata {};
  if (lstat(path.c_str(), &metadata) != 0)
    return errno == ENOENT;
  return S_ISREG(metadata.st_mode) && !S_ISLNK(metadata.st_mode) && metadata.st_uid == getuid();
}

void write_staged_file(const std::filesystem::path& path, const std::string& value) {
  const int descriptor = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  if (descriptor < 0)
    fail("output");
  size_t offset = 0;
  while (offset < value.size()) {
    const ssize_t written = write(descriptor, value.data() + offset, value.size() - offset);
    if (written <= 0) {
      close(descriptor);
      unlink(path.c_str());
      fail("output");
    }
    offset += static_cast<size_t>(written);
  }
  if (fsync(descriptor) != 0) {
    close(descriptor);
    unlink(path.c_str());
    fail("output");
  }
  close(descriptor);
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
    if (chdir(root.c_str()) != 0)
      _exit(127);
    execl(scanner.c_str(), scanner.c_str(), "--artifacts", static_cast<char*>(nullptr));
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

  const std::filesystem::path output = root / "generated";
  if (!safe_directory(root, false) || !safe_directory(output, true))
    fail("output");
  std::string template_path = (output / ".ra-catalog.XXXXXX").string();
  std::vector<char> template_bytes(template_path.begin(), template_path.end());
  template_bytes.push_back('\0');
  char* temporary_dir = mkdtemp(template_bytes.data());
  if (!temporary_dir)
    fail("output");
  const std::filesystem::path temporary(temporary_dir);
  try {
    struct Output {
      const char* name;
      const std::string* content;
      std::filesystem::path staged;
      std::filesystem::path target;
      std::filesystem::path backup;
      bool had_previous = false;
      bool installed = false;
    };
    std::array<Output, 4> outputs {{
      {"ra-game-3934.json", &json, temporary / "ra-game-3934.json", output / "ra-game-3934.json",
       temporary / "old-ra-game-3934.json"},
      {"achievement-catalog.md", &markdown, temporary / "achievement-catalog.md",
       output / "achievement-catalog.md", temporary / "old-achievement-catalog.md"},
      {"core-mapping-stubs.yaml", &yaml, temporary / "core-mapping-stubs.yaml",
       output / "core-mapping-stubs.yaml", temporary / "old-core-mapping-stubs.yaml"},
      {"catalog-diff.patch", &patch, temporary / "catalog-diff.patch", output / "catalog-diff.patch",
       temporary / "old-catalog-diff.patch"},
    }};
    for (const Output& entry : outputs) {
      if (!safe_regular_or_absent(entry.target))
        fail("output");
      write_staged_file(entry.staged, *entry.content);
    }
    if (!run_secret_scanner(root))
      fail("output");
    for (Output& entry : outputs) {
      if (access(entry.target.c_str(), F_OK) == 0) {
        if (rename(entry.target.c_str(), entry.backup.c_str()) != 0) {
          for (auto iterator = outputs.rbegin(); iterator != outputs.rend(); ++iterator)
            if (iterator->had_previous)
              rename(iterator->backup.c_str(), iterator->target.c_str());
          fail("output");
        }
        entry.had_previous = true;
      }
    }
    int successful_renames = 0;
    try {
      for (Output& entry : outputs) {
        if (g_install_failure_after_for_test == successful_renames ||
            chmod(entry.staged.c_str(), 0644) != 0 || rename(entry.staged.c_str(), entry.target.c_str()) != 0)
          fail("output");
        entry.installed = true;
        ++successful_renames;
      }
    } catch (...) {
      for (auto iterator = outputs.rbegin(); iterator != outputs.rend(); ++iterator) {
        if (iterator->installed)
          unlink(iterator->target.c_str());
        if (iterator->had_previous)
          rename(iterator->backup.c_str(), iterator->target.c_str());
      }
      throw;
    }
    for (const Output& entry : outputs)
      if (entry.had_previous)
        unlink(entry.backup.c_str());
    rmdir(temporary.c_str());
  } catch (...) {
    std::error_code ignored;
    std::filesystem::remove_all(temporary, ignored);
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
  if (!valid_raw_catalog_enums(response.body))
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
  if (raw.size() >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF &&
      static_cast<unsigned char>(raw[1]) == 0xBB && static_cast<unsigned char>(raw[2]) == 0xBF)
    raw.erase(0, 3);
  Credentials credentials;
  size_t offset = 0;
  while (offset <= raw.size()) {
    const size_t end = raw.find('\n', offset);
    std::string line = trim(raw.substr(offset, end - offset));
    if (!line.empty() && line[0] != '#') {
      const std::string lower = lower_ascii(line);
      constexpr const char* kUserLabel = "retroachievements user:";
      constexpr const char* kPassLabel = "pass:";
      if (lower.rfind(kUserLabel, 0) == 0) {
        if (!credentials.username.empty())
          fail("credential");
        credentials.username = trim(line.substr(std::strlen(kUserLabel)));
        if (credentials.username.empty())
          fail("credential");
      } else if (lower.rfind(kPassLabel, 0) == 0) {
        if (!credentials.password.empty())
          fail("credential");
        credentials.password = trim(line.substr(std::strlen(kPassLabel)));
        if (credentials.password.empty())
          fail("credential");
      } else {
        fail("credential");
      }
    }
    if (end == std::string::npos)
      break;
    offset = end + 1;
  }
  if (credentials.username.empty() || credentials.password.empty())
    fail("credential");
  return credentials;
}

HttpResponse NativeCurlTransport::post(const std::string& url, const std::string& content_type,
                                       const std::string& body) {
  if (url != kOfficialUrl || content_type != "application/x-www-form-urlencoded" ||
      !valid_form_body(body))
    fail("transport");
  CURL* curl = curl_easy_init();
  if (!curl)
    fail("transport");
  HttpResponse response;
  struct curl_slist* headers = nullptr;
  headers = curl_slist_append(headers, "Content-Type: application/x-www-form-urlencoded");
  if (!headers)
    fail("transport");
  const std::string user_agent_header = std::string("User-Agent: ") + kUserAgent;
  struct curl_slist* with_user_agent = curl_slist_append(headers, user_agent_header.c_str());
  if (!with_user_agent) {
    curl_slist_free_all(headers);
    fail("transport");
  }
  headers = with_user_agent;
  const bool setup_failed =
      curl_easy_setopt(curl, CURLOPT_URL, url.c_str()) ||
      curl_easy_setopt(curl, CURLOPT_POST, 1L) ||
      curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data()) ||
      curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size())) ||
      curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers) ||
      curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https") ||
      curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L) ||
      curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L) ||
      curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L) ||
      curl_easy_setopt(curl, CURLOPT_VERBOSE, 0L) ||
      curl_easy_setopt(curl, CURLOPT_PROXY, "") ||
      curl_easy_setopt(curl, CURLOPT_NOPROXY, "*") ||
      curl_easy_setopt(curl, CURLOPT_NETRC, CURL_NETRC_IGNORED) ||
      curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L) ||
      curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L) ||
      curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write) ||
      curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);
  if (setup_failed || curl_easy_perform(curl) != CURLE_OK ||
      curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.status) != CURLE_OK ||
      response.status < 200 || response.status >= 300) {
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    wipe(response.body);
    fail("transport");
  }
  curl_slist_free_all(headers);
  curl_easy_cleanup(curl);
  return response;
}

RequestShape build_login_request_for_test(const std::string& username, const std::string& password) {
  rc_api_login_request_t parameters {};
  parameters.username = username.c_str();
  parameters.password = password.c_str();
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

bool valid_catalog_form_body(const std::string& body) {
  return valid_form_body(body);
}

std::string sha256_hex(const std::string& value) {
  std::array<unsigned char, CC_SHA256_DIGEST_LENGTH> digest {};
  CC_SHA256(value.data(), static_cast<CC_LONG>(value.size()), digest.data());
  static constexpr char kHex[] = "0123456789abcdef";
  std::string output;
  output.reserve(digest.size() * 2);
  for (unsigned char byte : digest) {
    output.push_back(kHex[byte >> 4]);
    output.push_back(kHex[byte & 0x0F]);
  }
  return output;
}

Catalog parse_catalog_response(const std::string& body, long http_status) {
  if (!valid_raw_catalog_enums(body))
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
          achievement.definition_sha256 != sha256_hex(achievement.definition))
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
  Credentials credentials = credential_source.read();
  rc_api_login_request_t parameters {};
  parameters.username = credentials.username.c_str();
  parameters.password = credentials.password.c_str();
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
  SecureLoginResponse login;
  login.initialized = true;
  const int result = rc_api_process_login_server_response(&login.value, &server_response);
  wipe(response.body);
  if (result != RC_OK || !login.value.response.succeeded || !login.value.api_token ||
      !login.value.username || !login.value.username[0])
    fail("response");
  std::string token = login.value.api_token;
  StringWiper wipe_token {token};
  const std::string corrected_username = login.value.username;
  Catalog catalog = fetch_catalog(corrected_username, token, transport);
  install_outputs(catalog, project_root);
}

void set_install_failure_after_for_test(int successful_renames) {
  g_install_failure_after_for_test = successful_renames;
}

size_t cleanup_events_for_test() {
  return g_cleanup_events_for_test;
}

void reset_cleanup_events_for_test() {
  g_cleanup_events_for_test = 0;
}

}  // namespace dusk::ra_catalog
