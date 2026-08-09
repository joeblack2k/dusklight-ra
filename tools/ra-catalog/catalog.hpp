#ifndef DUSK_RA_CATALOG_HPP
#define DUSK_RA_CATALOG_HPP

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace dusk::ra_catalog {

constexpr uint32_t kGameId = 3934;
constexpr uint32_t kGameCubeConsoleId = 16;
constexpr const char* kGameHash = "0d02d0c796d09d6df9109ffba0dca877";

void wipe(std::string& value);

struct Credentials {
  std::string username;
  std::string password;
  std::string web_api_key;
  ~Credentials();
  Credentials() = default;
  Credentials(const Credentials&) = delete;
  Credentials& operator=(const Credentials&) = delete;
  Credentials(Credentials&&) noexcept = default;
  Credentials& operator=(Credentials&&) noexcept = default;
};

class CredentialSource {
 public:
  virtual ~CredentialSource() = default;
  virtual Credentials read() = 0;
};

class FixedCredentialSource final : public CredentialSource {
 public:
  explicit FixedCredentialSource(std::filesystem::path path);
  Credentials read() override;

 private:
  std::filesystem::path path_;
};

struct HttpResponse {
  long status = 0;
  std::string body;
  ~HttpResponse();
  HttpResponse() = default;
  HttpResponse(const HttpResponse&) = delete;
  HttpResponse& operator=(const HttpResponse&) = delete;
  HttpResponse(HttpResponse&&) noexcept = default;
  HttpResponse& operator=(HttpResponse&&) noexcept = default;
};

class HttpTransport {
 public:
  virtual ~HttpTransport() = default;
  virtual HttpResponse get(const std::string& url) = 0;
  virtual HttpResponse post(const std::string& url, const std::string& content_type,
                            const std::string& body) = 0;
};

class NativeCurlTransport final : public HttpTransport {
 public:
  HttpResponse get(const std::string& url) override;
  HttpResponse post(const std::string& url, const std::string& content_type,
                    const std::string& body) override;
};

bool valid_catalog_form_body(const std::string& body);

#ifdef DUSK_RA_CATALOG_TESTING
struct RequestShape {
  std::string url;
  std::string content_type;
  std::string post_data;
};

RequestShape build_login_request_for_test(const std::string& username,
                                          const std::string& password,
                                          const std::string& api_token = {});
RequestShape build_fetch_game_sets_request_for_test(const std::string& username,
                                                    const std::string& token);
using CredentialReadHookForTest = void (*)(int);
void set_credential_read_hook_for_test(CredentialReadHookForTest hook);
#endif

struct Achievement {
  uint32_t id = 0;
  uint32_t points = 0;
  std::string category;
  std::string title;
  std::string description;
  std::string achievement_type;
  std::string definition;
  std::string definition_sha256;
  int64_t server_updated = 0;
  std::string badge_name;
  std::string badge_url;
  std::string badge_locked_url;
};

struct Leaderboard {
  uint32_t id = 0;
  std::string title;
  std::string description;
  std::string definition;
  int format = 0;
  bool lower_is_better = false;
  bool hidden = false;
};

struct AchievementSet {
  uint32_t id = 0;
  uint32_t game_id = 0;
  std::string type;
  std::string title;
  std::string image_name;
  std::string image_url;
  std::vector<Achievement> achievements;
  std::vector<Leaderboard> leaderboards;
};

struct Catalog {
  uint32_t game_id = 0;
  uint32_t console_id = 0;
  uint32_t session_game_id = 0;
  std::string title;
  std::string image_name;
  std::string image_url;
  std::string rich_presence_script;
  std::vector<AchievementSet> sets;
};

std::string sha256_hex(const std::string& value);
Catalog parse_catalog_response(const std::string& body, long http_status);
Catalog parse_web_api_catalog_response(const std::string& body, long http_status);
void validate_catalog(const Catalog& catalog);
std::string render_catalog_json(const Catalog& catalog);
std::string render_catalog_markdown(const Catalog& catalog);
std::string render_mapping_stubs_yaml(const Catalog& catalog);

void sync_catalog(CredentialSource& credentials, HttpTransport& transport,
                  const std::filesystem::path& project_root);
#ifdef DUSK_RA_CATALOG_TESTING
void set_install_failure_after_for_test(int successful_renames);
size_t cleanup_events_for_test();
void reset_cleanup_events_for_test();
bool cleanup_buffers_were_zeroized_for_test();
#endif

}  // namespace dusk::ra_catalog
#endif
