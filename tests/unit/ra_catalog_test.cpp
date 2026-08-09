#include "catalog.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <array>
#include <cstring>
#include <filesystem>
#include <functional>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
using dusk::ra_catalog::Catalog;

namespace {

[[noreturn]] void fail(const char* message) {
  throw std::runtime_error(message);
}

void require(bool condition, const char* message) {
  if (!condition)
    fail(message);
}

std::string read_file(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void write_file(const fs::path& path, const std::string& contents, mode_t mode = 0600) {
  std::ofstream output(path, std::ios::binary);
  output << contents;
  output.close();
  chmod(path.c_str(), mode);
}

bool has_staging_directory(const fs::path& generated) {
  if (!fs::is_directory(generated))
    return false;
  for (const fs::directory_entry& entry : fs::directory_iterator(generated))
    if (entry.path().filename().string().rfind(".ra-catalog.", 0) == 0)
      return true;
  return false;
}

void mutate_credential_metadata(int descriptor) {
  struct stat metadata {};
  if (fstat(descriptor, &metadata) != 0)
    fail("credential mutation setup failed");
  std::array<timespec, 2> times {{metadata.st_atimespec, metadata.st_mtimespec}};
  if (++times[1].tv_nsec == 1000000000L) {
    times[1].tv_nsec = 0;
    ++times[1].tv_sec;
  }
  if (futimens(descriptor, times.data()) != 0)
    fail("credential mutation failed");
}

bool throws(const std::function<void()>& action) {
  try {
    action();
  } catch (...) {
    return true;
  }
  return false;
}

struct CapturedOutput {
  bool threw = false;
  std::string text;
};

CapturedOutput capture_output(const std::function<void()>& action) {
  int pipe_descriptors[2] {};
  require(pipe(pipe_descriptors) == 0, "output capture pipe failed");
  std::cout.flush();
  std::cerr.flush();
  const int saved_stdout = dup(STDOUT_FILENO);
  const int saved_stderr = dup(STDERR_FILENO);
  require(saved_stdout >= 0 && saved_stderr >= 0, "output capture duplicate failed");
  require(dup2(pipe_descriptors[1], STDOUT_FILENO) >= 0 &&
              dup2(pipe_descriptors[1], STDERR_FILENO) >= 0,
          "output capture redirect failed");
  close(pipe_descriptors[1]);
  CapturedOutput captured;
  captured.threw = throws(action);
  std::cout.flush();
  std::cerr.flush();
  require(dup2(saved_stdout, STDOUT_FILENO) >= 0 && dup2(saved_stderr, STDERR_FILENO) >= 0,
          "output capture restore failed");
  close(saved_stdout);
  close(saved_stderr);
  std::array<char, 256> buffer {};
  ssize_t count = 0;
  while ((count = read(pipe_descriptors[0], buffer.data(), buffer.size())) > 0)
    captured.text.append(buffer.data(), static_cast<size_t>(count));
  require(count == 0 && close(pipe_descriptors[0]) == 0, "output capture read failed");
  return captured;
}

std::string replace_once(std::string value, const std::string& needle, const std::string& replacement) {
  const size_t position = value.find(needle);
  require(position != std::string::npos, "fixture replacement missing");
  value.replace(position, needle.size(), replacement);
  return value;
}

class StaticCredentials final : public dusk::ra_catalog::CredentialSource {
 public:
  dusk::ra_catalog::Credentials read() override {
    dusk::ra_catalog::Credentials credentials;
    credentials.username = "placeholder-user";
    credentials.password = "placeholder-password";
    return credentials;
  }
};

class WebApiCredentials final : public dusk::ra_catalog::CredentialSource {
 public:
  dusk::ra_catalog::Credentials read() override {
    dusk::ra_catalog::Credentials credentials;
    credentials.username = "placeholder-user";
    credentials.web_api_key = "1234567890123456" "7890123456789012";
    return credentials;
  }
};

class FakeTransport final : public dusk::ra_catalog::HttpTransport {
 public:
  explicit FakeTransport(std::string catalog) : catalog_(std::move(catalog)) {}

  dusk::ra_catalog::HttpResponse get(const std::string&) override {
    throw std::runtime_error("unexpected GET");
  }

  dusk::ra_catalog::HttpResponse post(const std::string& url, const std::string& content_type,
                                      const std::string& body) override {
    require(url == "https://retroachievements.org/dorequest.php", "unexpected request URL");
    require(content_type == "application/x-www-form-urlencoded", "unexpected request content type");
    calls_.push_back(body);
    dusk::ra_catalog::HttpResponse response;
    response.status = 200;
    response.body = calls_.size() == 1
        ? "{\"Success\":true,\"User\":\"Placeholder Corrected\",\"Token\":\"placeholder-token\"}"
        : catalog_;
    return response;
  }

  const std::vector<std::string>& calls() const { return calls_; }

 private:
  std::string catalog_;
  std::vector<std::string> calls_;
};

class FakeWebApiTransport final : public dusk::ra_catalog::HttpTransport {
 public:
  explicit FakeWebApiTransport(std::string catalog) : catalog_(std::move(catalog)) {}

  dusk::ra_catalog::HttpResponse get(const std::string& url) override {
    require(url.rfind(
                "https://retroachievements.org/API/API_GetGameExtended.php?y=", 0) == 0 &&
                url.rfind("&i=3934&f=3") == url.size() - std::strlen("&i=3934&f=3"),
            "unexpected Web API request");
    ++calls_;
    dusk::ra_catalog::HttpResponse response;
    response.status = 200;
    response.body = catalog_;
    return response;
  }

  dusk::ra_catalog::HttpResponse post(const std::string&, const std::string&,
                                      const std::string&) override {
    throw std::runtime_error("unexpected POST");
  }

  int calls() const { return calls_; }

 private:
  std::string catalog_;
  int calls_ = 0;
};

class ThrowingTransport final : public dusk::ra_catalog::HttpTransport {
 public:
  dusk::ra_catalog::HttpResponse get(const std::string&) override {
    throw std::runtime_error("synthetic transport failure");
  }

  dusk::ra_catalog::HttpResponse post(const std::string&, const std::string&, const std::string&) override {
    if (++calls_ == 1) {
      dusk::ra_catalog::HttpResponse response;
      response.status = 200;
      response.body = "{\"Success\":true,\"User\":\"Placeholder Corrected\",\"Token\":\"placeholder-token\"}";
      return response;
    }
    throw std::runtime_error("synthetic transport failure");
  }

 private:
  int calls_ = 0;
};

void copy_scanner(const fs::path& root) {
  const fs::path project = fs::path(__FILE__).parent_path().parent_path().parent_path();
  fs::create_directories(root / "scripts");
  fs::copy_file(project / "scripts/check-no-secrets.sh", root / "scripts/check-no-secrets.sh",
                fs::copy_options::overwrite_existing);
  chmod((root / "scripts/check-no-secrets.sh").c_str(), 0700);
}

void test_credentials(const fs::path& root) {
  const fs::path credentials = root / "ra.md";
  write_file(credentials, "\xEF\xBB\xBF# ignored\n\nRetroAchievements USER:  placeholder-user  \nPASS:  placeholder-password \n");
  dusk::ra_catalog::FixedCredentialSource source(credentials);
  auto values = source.read();
  require(values.username == "placeholder-user" && values.password == "placeholder-password" &&
              values.web_api_key.empty(),
          "credential parsing failed");
  const std::string web_api_key = "1234567890123456" "7890123456789012";
  write_file(credentials, "RetroAchievements user: placeholder-user\nweb api key: " +
                              web_api_key + "\n");
  auto token_values = source.read();
  require(token_values.username == "placeholder-user" && token_values.password.empty() &&
              token_values.web_api_key == web_api_key,
          "token credential parsing failed");
  dusk::ra_catalog::set_credential_read_hook_for_test(mutate_credential_metadata);
  require(throws([&] { source.read(); }), "credential metadata mutation accepted");
  dusk::ra_catalog::set_credential_read_hook_for_test(nullptr);

  chmod(credentials.c_str(), 0644);
  require(throws([&] { source.read(); }), "credential mode accepted");
  chmod(credentials.c_str(), 0600);
  unlink(credentials.c_str());
  require(throws([&] { source.read(); }), "missing credential accepted");

  write_file(credentials, "RetroAchievements user: one\npass: two\npass: three\n");
  require(throws([&] { source.read(); }), "duplicate credential accepted");
  write_file(credentials,
             "RetroAchievements user: one\npass: two\nweb api key: three\n");
  require(throws([&] { source.read(); }), "ambiguous credential accepted");
  write_file(credentials, "RetroAchievements user: \npass: two\n");
  require(throws([&] { source.read(); }), "empty credential accepted");
  write_file(credentials, "unknown: value\n");
  require(throws([&] { source.read(); }), "unknown credential line accepted");
  write_file(credentials, "RetroAchievements user: \xC3\x28\npass: two\n");
  require(throws([&] { source.read(); }), "malformed UTF-8 accepted");
  write_file(credentials, std::string(16 * 1024 + 1, 'a'));
  require(throws([&] { source.read(); }), "oversized credential accepted");
  unlink(credentials.c_str());
  write_file(root / "target", "RetroAchievements user: one\npass: two\n");
  symlink((root / "target").c_str(), credentials.c_str());
  require(throws([&] { source.read(); }), "symlink credential accepted");
  unlink(credentials.c_str());
  link((root / "target").c_str(), credentials.c_str());
  require(throws([&] { source.read(); }), "hard-linked credential accepted");
  unlink(credentials.c_str());
}

void test_requests_and_catalog(std::string fixture) {
  const auto login = dusk::ra_catalog::build_login_request_for_test("placeholder-user", "placeholder-password");
  require(login.post_data.find("r=login2") != std::string::npos &&
              login.post_data.find("p=placeholder-password") != std::string::npos,
          "login request serialization failed");
  const auto token_login = dusk::ra_catalog::build_login_request_for_test(
      "placeholder-user", "", "placeholder-token");
  require(token_login.post_data.find("r=login2") != std::string::npos &&
              token_login.post_data.find("t=placeholder-token") != std::string::npos,
          "token login request serialization failed");
  const auto fetch = dusk::ra_catalog::build_fetch_game_sets_request_for_test("placeholder-user", "placeholder-token");
  require(fetch.post_data.find("r=achievementsets") != std::string::npos &&
              fetch.post_data.find("g=3934") != std::string::npos,
          "fetch request serialization failed");
  require(dusk::ra_catalog::valid_catalog_form_body(
              "r=login2&u=placeholder-user&p=placeholder-password"),
          "login form rejected");
  require(dusk::ra_catalog::valid_catalog_form_body(
              "r=login2&u=placeholder-user&t=placeholder-token"),
          "token login form rejected");
  require(dusk::ra_catalog::valid_catalog_form_body(
              "r=achievementsets&u=placeholder-user&t=placeholder-token&g=3934"),
          "catalog form rejected");
  require(!dusk::ra_catalog::valid_catalog_form_body(
              "r=achievementsets&u=placeholder-user&t=placeholder-token&g=1") &&
              !dusk::ra_catalog::valid_catalog_form_body(
              "r=login2&u=placeholder-user&p=one&p=two") &&
              !dusk::ra_catalog::valid_catalog_form_body(
              "r=login2&u=placeholder-user&p=one&x=two") &&
              !dusk::ra_catalog::valid_catalog_form_body("r=login2&u=%zz&p=one"),
          "invalid form accepted");
  require(!dusk::ra_catalog::valid_catalog_form_body(std::string(64 * 1024 + 1, 'a')),
          "oversized form accepted");

  Catalog catalog = dusk::ra_catalog::parse_catalog_response(fixture, 200);
  require(catalog.sets.size() == 2 && catalog.sets[0].type == "core" &&
              catalog.sets[0].achievements[0].id == 101,
          "catalog ordering failed");
  require(catalog.sets[0].achievements[0].definition_sha256 ==
              "9a6d146062c9d549e3ca3966eb58eb1fec82c91730cda4c2386f264a9987a517",
          "unescaped UTF-8 definition hash failed");
  require(dusk::ra_catalog::sha256_hex("abc") ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "SHA-256 known vector failed");
  fixture.clear();
  require(catalog.sets[0].achievements[0].definition == "0=1_\xC3\xA9",
          "response ownership copy failed");
  require(catalog.session_game_id == 3934 && catalog.rich_presence_script == "Display: Synthetic",
          "catalog metadata ownership failed");

  const std::string json = dusk::ra_catalog::render_catalog_json(catalog);
  const std::string markdown = dusk::ra_catalog::render_catalog_markdown(catalog);
  const std::string yaml = dusk::ra_catalog::render_mapping_stubs_yaml(catalog);
  require(json.find("\"submit_status\": \"submit-out-of-scope\"") != std::string::npos,
          "leaderboard deferred status missing");
  require(json.find("\"session_game_id\": 3934") != std::string::npos &&
              json.find("\"rich_presence_script\": \"Display: Synthetic\"") != std::string::npos,
          "catalog metadata rendering failed");
  require(json == dusk::ra_catalog::render_catalog_json(catalog), "catalog rendering is not deterministic");
  Catalog changed_hash = catalog;
  changed_hash.sets[0].achievements[0].definition_sha256 = "bad";
  require(throws([&] { dusk::ra_catalog::render_catalog_json(changed_hash); }),
          "definition hash mismatch accepted");
  Catalog empty_core = catalog;
  empty_core.sets[0].achievements.clear();
  require(throws([&] { dusk::ra_catalog::render_catalog_json(empty_core); }),
          "empty core set accepted");
  Catalog wrong_core_game = catalog;
  wrong_core_game.sets[0].game_id = 1;
  require(throws([&] { dusk::ra_catalog::render_catalog_json(wrong_core_game); }),
          "wrong core game association accepted");
  require(markdown.find("Leaderboard submission is out of scope.") != std::string::npos,
          "leaderboard markdown boundary missing");
  require(markdown.find("Core \\| Escaped") != std::string::npos, "markdown escaping failed");
  require(yaml.find("achievement_id: 101") != std::string::npos &&
              yaml.find("achievement_id: 202") == std::string::npos &&
              yaml.find("achievement_id: 303") == std::string::npos,
          "mapping stubs include non-core items");

  const std::string web_api_fixture =
      R"({"ID":3934,"Title":"Synthetic Web Game","ConsoleID":16,"ImageIcon":"/Images/game.png",)"
      R"("Achievements":{"101":{"ID":101,"Title":"First","Description":"First fact",)"
      R"("Points":5,"MemAddr":"00000000000000000000000000000001","BadgeName":"101","DateModified":"2026-08-08 12:00:00",)"
      R"("type":null}}})";
  const Catalog web_catalog =
      dusk::ra_catalog::parse_web_api_catalog_response(web_api_fixture, 200);
  require(web_catalog.sets.size() == 1 && web_catalog.sets[0].type == "core" &&
              web_catalog.sets[0].achievements.size() == 1 &&
              web_catalog.sets[0].achievements[0].achievement_type == "standard" &&
              web_catalog.sets[0].achievements[0].definition ==
                  "md5:00000000000000000000000000000001",
          "Web API catalog parsing failed");
}

void test_invalid_catalogs(const std::string& fixture) {
  require(!throws([&] { dusk::ra_catalog::parse_catalog_response(
              replace_once(fixture, "\"AchievementSetId\": 700,\n      \"GameId\": 3934",
                           "\"AchievementSetId\": 700,\n      \"GameId\": 700"), 200); }),
          "subset legacy game ID rejected");
  require(throws([&] { dusk::ra_catalog::parse_catalog_response(
              replace_once(fixture, "\"GameId\": 3934", "\"GameId\": 1"), 200); }),
          "wrong game accepted");
  require(throws([&] { dusk::ra_catalog::parse_catalog_response(
              replace_once(fixture, "\"ConsoleId\": 16", "\"ConsoleId\": 1"), 200); }),
          "wrong console accepted");
  require(throws([&] { dusk::ra_catalog::parse_catalog_response(
              replace_once(fixture, "\"Type\": \"specialty\"", "\"Type\": \"core\""), 200); }),
          "multiple core sets accepted");
  require(throws([&] { dusk::ra_catalog::parse_catalog_response(
              replace_once(fixture, "\"ID\": 202", "\"ID\": 101"), 200); }),
          "duplicate achievement accepted");
  require(throws([&] { dusk::ra_catalog::parse_catalog_response(
              replace_once(fixture, "\"ID\": 404", "\"ID\": 101"), 200); }),
          "duplicate cross-item IDs accepted");
  require(throws([&] { dusk::ra_catalog::parse_catalog_response(
              replace_once(fixture, "\"Type\": \"specialty\"", "\"Type\": \"unknown\""), 200); }),
          "unknown set type accepted");
  require(throws([&] { dusk::ra_catalog::parse_catalog_response(
              replace_once(fixture, "\"Type\": \"progression\"", "\"Type\": \"unknown\""), 200); }),
          "unknown achievement type accepted");
  require(throws([&] { dusk::ra_catalog::parse_catalog_response(
              replace_once(fixture, "\"Flags\": 5", "\"Flags\": 9"), 200); }),
          "unknown achievement category accepted");
}

void test_sync_outputs(const fs::path& root, const std::string& fixture) {
  fs::create_directories(root / "generated");
  copy_scanner(root);
  write_file(root / "generated/ra-game-3934.json", "{\"old\":true}\n", 0644);
  require(std::system(("git -C " + root.string() + " init -q && git -C " + root.string() +
                       " config user.name test && git -C " + root.string() +
                       " config user.email test@example.invalid && git -C " + root.string() +
                       " add generated/ra-game-3934.json && git -C " + root.string() +
                       " commit -qm baseline").c_str()) == 0,
          "temporary git fixture failed");
  const std::string web_api_fixture =
      R"({"ID":3934,"Title":"Synthetic Web Game","ConsoleID":16,"ImageIcon":"/Images/game.png",)"
      R"("Achievements":{"101":{"ID":101,"Title":"First","Description":"First fact",)"
      R"("Points":5,"MemAddr":"00000000000000000000000000000001","BadgeName":"101","DateModified":"2026-08-08 12:00:00",)"
      R"("type":"progression"}}})";
  WebApiCredentials web_credentials;
  FakeWebApiTransport web_transport(web_api_fixture);
  dusk::ra_catalog::sync_catalog(web_credentials, web_transport, root);
  require(web_transport.calls() == 1 &&
              read_file(root / "generated/ra-game-3934.json").find("Synthetic Web Game") !=
                  std::string::npos,
          "Web API sync route failed");
  write_file(root / "generated/ra-game-3934.json", "{\"old\":true}\n", 0644);
  StaticCredentials credentials;
  FakeTransport transport(fixture);
  dusk::ra_catalog::sync_catalog(credentials, transport, root);
  require(transport.calls().size() == 2 && transport.calls()[0].find("r=login2") != std::string::npos &&
              transport.calls()[1].find("r=achievementsets") != std::string::npos &&
              transport.calls()[1].find("u=Placeholder+Corrected") != std::string::npos,
          "sync request sequence failed");
  const std::string first_json = read_file(root / "generated/ra-game-3934.json");
  require(!has_staging_directory(root / "generated"), "success left staging output");
  require(read_file(root / "generated/catalog-diff.patch").find("--- a/generated/ra-game-3934.json") == 0,
          "changed diff labels missing");
  write_file(root / "generated/ra-game-3934.json", "{\"old\":true}\n", 0644);
  require(std::system(("git -C " + root.string() +
                       " apply --check generated/catalog-diff.patch").c_str()) == 0,
          "first diff is not applyable");
  write_file(root / "generated/ra-game-3934.json", first_json, 0644);
  require(std::system(("git -C " + root.string() + " add generated/ra-game-3934.json && git -C " +
                       root.string() + " commit -qm canonical").c_str()) == 0,
          "temporary canonical commit failed");
  FakeTransport unchanged(fixture);
  dusk::ra_catalog::sync_catalog(credentials, unchanged, root);
  require(read_file(root / "generated/ra-game-3934.json") == first_json &&
              read_file(root / "generated/catalog-diff.patch").empty(),
          "no-change diff failed");
  require(!has_staging_directory(root / "generated"), "no-change left staging output");
  const std::string changed = replace_once(fixture, "Synthetic Game", "Synthetic Game Changed");
  FakeTransport changed_transport(changed);
  dusk::ra_catalog::sync_catalog(credentials, changed_transport, root);
  require(!read_file(root / "generated/catalog-diff.patch").empty(), "changed diff missing");
  write_file(root / "generated/ra-game-3934.json", first_json, 0644);
  require(std::system(("git -C " + root.string() +
                       " apply --check generated/catalog-diff.patch").c_str()) == 0,
          "changed diff is not applyable");
  require(!has_staging_directory(root / "generated"), "changed output left staging");
  write_file(root / "generated/ra-game-3934.json",
             read_file(root / "generated/ra-game-3934.json"), 0644);

  const std::array<std::pair<const char*, const char*>, 4> preserved {{
    {"ra-game-3934.json", "old-json\n"},
    {"achievement-catalog.md", "old-markdown\n"},
    {"core-mapping-stubs.yaml", "old-yaml\n"},
    {"catalog-diff.patch", "old-patch\n"},
  }};
  for (const auto& entry : preserved)
    write_file(root / "generated" / entry.first, entry.second, 0644);
  dusk::ra_catalog::set_install_failure_after_for_test(2);
  FakeTransport rollback(fixture);
  require(throws([&] { dusk::ra_catalog::sync_catalog(credentials, rollback, root); }),
          "synthetic rename failure accepted");
  dusk::ra_catalog::set_install_failure_after_for_test(-1);
  for (const auto& entry : preserved)
    require(read_file(root / "generated" / entry.first) == entry.second, "rename rollback lost output");
  require(!has_staging_directory(root / "generated"), "rollback left staging output");

  FakeTransport invalid(replace_once(fixture, "\"ConsoleId\": 16", "\"ConsoleId\": 1"));
  require(throws([&] { dusk::ra_catalog::sync_catalog(credentials, invalid, root); }),
          "catalog validation failure accepted");
  for (const auto& entry : preserved)
    require(read_file(root / "generated" / entry.first) == entry.second, "validation failure replaced output");
  require(!has_staging_directory(root / "generated"), "validation failure left staging output");

  const std::string synthetic_token = "1234567890123456" "7890123456789012";
  const std::string secret_fixture = replace_once(
      fixture, "https://example.invalid/badge.png",
      std::string("https://retroachievements.org/API?token=") + synthetic_token + "&x=1");
  FakeTransport secret(secret_fixture);
  const CapturedOutput scanner_rejection = capture_output(
      [&] { dusk::ra_catalog::sync_catalog(credentials, secret, root); });
  require(scanner_rejection.threw,
          "scanner accepted synthetic metadata secret");
  require(scanner_rejection.text.empty(), "scanner diagnostic escaped output boundary");
  for (const auto& entry : preserved)
    require(read_file(root / "generated" / entry.first) == entry.second, "scanner failure replaced output");
  require(!has_staging_directory(root / "generated"), "scanner failure left staging output");

  fs::remove(root / "generated/catalog-diff.patch");
  fs::create_symlink(root / "generated-target", root / "generated/catalog-diff.patch");
  FakeTransport target_symlink(fixture);
  require(throws([&] { dusk::ra_catalog::sync_catalog(credentials, target_symlink, root); }),
          "individual output symlink accepted");
  for (const auto& entry : preserved) {
    const fs::path output = root / "generated" / entry.first;
    if (std::string(entry.first) == "catalog-diff.patch")
      require(fs::is_symlink(output), "output symlink was replaced");
    else
      require(read_file(output) == entry.second, "output symlink failure replaced output");
  }
  require(!has_staging_directory(root / "generated"), "target symlink failure left staging output");
  fs::remove(root / "generated/catalog-diff.patch");
  write_file(root / "generated/catalog-diff.patch", "old-patch\n", 0644);

  fs::remove_all(root / "generated");
  fs::create_directory(root / "generated-target");
  fs::create_symlink(root / "generated-target", root / "generated");
  FakeTransport symlinked(fixture);
  require(throws([&] { dusk::ra_catalog::sync_catalog(credentials, symlinked, root); }),
          "generated symlink accepted");
  require(!has_staging_directory(root / "generated-target"), "output directory symlink left staging");
}

void test_transport_cleanup(const fs::path& root) {
  copy_scanner(root);
  StaticCredentials credentials;
  ThrowingTransport transport;
  dusk::ra_catalog::reset_cleanup_events_for_test();
  require(throws([&] { dusk::ra_catalog::sync_catalog(credentials, transport, root); }),
          "throwing transport accepted");
  require(dusk::ra_catalog::cleanup_events_for_test() >= 3, "RAII cleanup guard was not reached");
  require(dusk::ra_catalog::cleanup_buffers_were_zeroized_for_test(),
          "RAII cleanup did not zeroize rcheevos buffers");
}

}  // namespace

int main() {
  char temporary[] = "/tmp/dusk-ra-catalog-test.XXXXXX";
  char* root_path = mkdtemp(temporary);
  if (!root_path)
    return 1;
  const fs::path root(root_path);
  try {
    const fs::path source = fs::path(__FILE__).parent_path().parent_path() / "fixtures/ra-game-sets.json";
    const std::string fixture = read_file(source);
    test_credentials(root);
    test_requests_and_catalog(fixture);
    test_invalid_catalogs(fixture);
    test_sync_outputs(root, fixture);
    test_transport_cleanup(root);
    fs::remove_all(root);
    std::cout << "ra-catalog tests: passed\n";
    return 0;
  } catch (const std::exception& error) {
    fs::remove_all(root);
    std::cerr << "ra-catalog test: " << error.what() << "\n";
    return 1;
  }
}
