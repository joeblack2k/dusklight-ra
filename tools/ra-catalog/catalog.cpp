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
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace dusk::ra_catalog {
namespace {

constexpr size_t kMaxCredentialBytes = 16 * 1024;
constexpr size_t kMaxResponseBytes = 1024 * 1024;
constexpr const char* kOfficialUrl = "https://retroachievements.org/dorequest.php";

[[noreturn]] void fail(const char* category) {
  throw std::runtime_error(category);
}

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
      metadata.st_size < 0 || static_cast<uintmax_t>(metadata.st_size) > kMaxCredentialBytes) {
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

RequestShape copy_request(rc_api_request_t& request) {
  RequestShape copy{optional_string(request.url), optional_string(request.content_type),
                    optional_string(request.post_data)};
  erase_c_string(request.post_data);
  rc_api_destroy_request(&request);
  return copy;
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
  catalog.title = optional_string(response.title);
  catalog.image_name = optional_string(response.image_name);
  catalog.image_url = optional_string(response.image_url);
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

std::string make_patch(const std::string& old_value, const std::string& new_value) {
  if (old_value == new_value)
    return "";
  std::string patch = "--- a/generated/ra-game-3934.json\n+++ b/generated/ra-game-3934.json\n";
  const size_t old_lines = old_value.empty() ? 0 : std::count(old_value.begin(), old_value.end(), '\n');
  const size_t new_lines = new_value.empty() ? 0 : std::count(new_value.begin(), new_value.end(), '\n');
  patch += "@@ -" + std::to_string(old_lines ? 1 : 0) + "," + std::to_string(old_lines) +
           " +" + std::to_string(new_lines ? 1 : 0) + "," + std::to_string(new_lines) + " @@\n";
  size_t start = 0;
  while (start < old_value.size()) {
    const size_t end = old_value.find('\n', start);
    patch += "-" + old_value.substr(start, end - start) + "\n";
    start = end == std::string::npos ? old_value.size() : end + 1;
  }
  start = 0;
  while (start < new_value.size()) {
    const size_t end = new_value.find('\n', start);
    patch += "+" + new_value.substr(start, end - start) + "\n";
    start = end == std::string::npos ? new_value.size() : end + 1;
  }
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

bool public_output(const std::string& value) {
  const std::string lower = lower_ascii(value);
  return lower.find("retroachievements user:") == std::string::npos &&
         lower.find("\npass:") == std::string::npos &&
         lower.find("\ntoken=") == std::string::npos &&
         lower.find("\napi_token=") == std::string::npos;
}

bool private_output_is_public(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input)
    return false;
  std::string value((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  const bool safe = public_output(value);
  wipe(value);
  return safe;
}

void write_private_file(const std::filesystem::path& path, const std::string& value) {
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

void install_file(const std::filesystem::path& temporary, const std::filesystem::path& target) {
  if (chmod(temporary.c_str(), 0644) != 0 || rename(temporary.c_str(), target.c_str()) != 0)
    fail("output");
}

void install_outputs(const Catalog& catalog, const std::filesystem::path& root) {
  validate_catalog(catalog);
  const std::string json = render_catalog_json(catalog);
  const std::string markdown = render_catalog_markdown(catalog);
  const std::string yaml = render_mapping_stubs_yaml(catalog);
  const std::string patch = make_patch(head_catalog(root), json);

  const std::filesystem::path private_root = root / ".state/private";
  std::filesystem::create_directories(private_root);
  std::string template_path = (private_root / "ra-catalog.XXXXXX").string();
  std::vector<char> template_bytes(template_path.begin(), template_path.end());
  template_bytes.push_back('\0');
  char* temporary_dir = mkdtemp(template_bytes.data());
  if (!temporary_dir)
    fail("output");
  const std::filesystem::path temporary(temporary_dir);
  const std::filesystem::path output = root / "generated";
  std::filesystem::create_directories(output);
  try {
    const auto temporary_json = temporary / "ra-game-3934.json";
    const auto temporary_markdown = temporary / "achievement-catalog.md";
    const auto temporary_yaml = temporary / "core-mapping-stubs.yaml";
    const auto temporary_patch = temporary / "catalog-diff.patch";
    write_private_file(temporary_json, json);
    write_private_file(temporary_markdown, markdown);
    write_private_file(temporary_yaml, yaml);
    write_private_file(temporary_patch, patch);
    if (!private_output_is_public(temporary_json) || !private_output_is_public(temporary_markdown) ||
        !private_output_is_public(temporary_yaml) || !private_output_is_public(temporary_patch))
      fail("output");
    install_file(temporary_json, output / "ra-game-3934.json");
    install_file(temporary_markdown, output / "achievement-catalog.md");
    install_file(temporary_yaml, output / "core-mapping-stubs.yaml");
    install_file(temporary_patch, output / "catalog-diff.patch");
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
  rc_api_request_t request {};
  if (rc_api_init_fetch_game_sets_request(&request, &parameters) != RC_OK)
    fail("request");
  std::string url = optional_string(request.url);
  std::string content_type = optional_string(request.content_type);
  std::string post = optional_string(request.post_data);
  struct WipeOnExit {
    std::string& value;
    ~WipeOnExit() { wipe(value); }
  } wipe_post {post};
  HttpResponse response = transport.post(url, content_type, post);
  erase_c_string(request.post_data);
  rc_api_destroy_request(&request);
  rc_api_server_response_t server_response {response.body.data(), response.body.size(),
                                            static_cast<int>(response.status)};
  rc_api_fetch_game_sets_response_t parsed {};
  const int result = rc_api_process_fetch_game_sets_server_response(&parsed, &server_response);
  wipe(response.body);
  if (result != RC_OK || !parsed.response.succeeded) {
    rc_api_destroy_fetch_game_sets_response(&parsed);
    fail("response");
  }
  Catalog catalog = copied_catalog(parsed);
  rc_api_destroy_fetch_game_sets_response(&parsed);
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
  if (url != kOfficialUrl || content_type != "application/x-www-form-urlencoded" || body.empty())
    fail("transport");
  CURL* curl = curl_easy_init();
  if (!curl)
    fail("transport");
  HttpResponse response;
  struct curl_slist* headers = nullptr;
  headers = curl_slist_append(headers, "Content-Type: application/x-www-form-urlencoded");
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
  rc_api_request_t request {};
  if (rc_api_init_login_request(&request, &parameters) != RC_OK)
    fail("request");
  return copy_request(request);
}

RequestShape build_fetch_game_sets_request_for_test(const std::string& username,
                                                    const std::string& token) {
  rc_api_fetch_game_sets_request_t parameters {};
  parameters.username = username.c_str();
  parameters.api_token = token.c_str();
  parameters.game_id = kGameId;
  rc_api_request_t request {};
  if (rc_api_init_fetch_game_sets_request(&request, &parameters) != RC_OK)
    fail("request");
  return copy_request(request);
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
  rc_api_server_response_t server_response {body.data(), body.size(), static_cast<int>(http_status)};
  rc_api_fetch_game_sets_response_t parsed {};
  const int result = rc_api_process_fetch_game_sets_server_response(&parsed, &server_response);
  if (result != RC_OK || !parsed.response.succeeded) {
    rc_api_destroy_fetch_game_sets_response(&parsed);
    fail("response");
  }
  Catalog catalog = copied_catalog(parsed);
  rc_api_destroy_fetch_game_sets_response(&parsed);
  validate_catalog(catalog);
  return catalog;
}

void validate_catalog(const Catalog& catalog) {
  if (catalog.game_id != kGameId || catalog.console_id != kGameCubeConsoleId)
    fail("catalog");
  uint32_t core_sets = 0;
  std::set<uint32_t> set_ids;
  std::set<uint32_t> item_ids;
  for (const auto& set : catalog.sets) {
    if (!set.id || !set_ids.insert(set.id).second)
      fail("catalog");
    if (set.type == "core")
      ++core_sets;
    for (const auto& achievement : set.achievements)
      if (!achievement.id || !item_ids.insert(achievement.id).second)
        fail("catalog");
    for (const auto& leaderboard : set.leaderboards)
      if (!leaderboard.id || !item_ids.insert(leaderboard.id).second)
        fail("catalog");
  }
  if (core_sets != 1)
    fail("catalog");
}

std::string render_catalog_json(const Catalog& catalog) {
  validate_catalog(catalog);
  std::string output = "{\n  ";
  json_key(output, "schema"); json_string(output, "dusk.ra-game-catalog.v1");
  output += ",\n  "; json_key(output, "game");
  output += "{\n    "; json_key(output, "game_id"); output += std::to_string(catalog.game_id);
  output += ",\n    "; json_key(output, "console_id"); output += std::to_string(catalog.console_id);
  output += ",\n    "; json_key(output, "title"); json_string(output, catalog.title);
  output += ",\n    "; json_key(output, "image_name"); json_string(output, catalog.image_name);
  output += ",\n    "; json_key(output, "image_url"); json_string(output, catalog.image_url);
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
  rc_api_request_t request {};
  if (rc_api_init_login_request(&request, &parameters) != RC_OK)
    fail("request");
  std::string url = optional_string(request.url);
  std::string content_type = optional_string(request.content_type);
  std::string post = optional_string(request.post_data);
  struct WipeOnExit {
    std::string& value;
    ~WipeOnExit() { wipe(value); }
  } wipe_post {post};
  HttpResponse response = transport.post(url, content_type, post);
  erase_c_string(request.post_data);
  rc_api_destroy_request(&request);
  wipe(credentials.password);
  rc_api_server_response_t server_response {response.body.data(), response.body.size(),
                                            static_cast<int>(response.status)};
  rc_api_login_response_t login {};
  const int result = rc_api_process_login_server_response(&login, &server_response);
  wipe(response.body);
  if (result != RC_OK || !login.response.succeeded || !login.api_token) {
    rc_api_destroy_login_response(&login);
    fail("response");
  }
  std::string token = login.api_token;
  struct WipeTokenOnExit {
    std::string& value;
    ~WipeTokenOnExit() { wipe(value); }
  } wipe_token {token};
  erase_c_string(login.api_token);
  rc_api_destroy_login_response(&login);
  Catalog catalog = fetch_catalog(credentials.username, token, transport);
  install_outputs(catalog, project_root);
}

}  // namespace dusk::ra_catalog
