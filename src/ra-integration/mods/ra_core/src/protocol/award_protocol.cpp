#include "protocol/award_protocol.hpp"

extern "C" {
#include "rc_api_runtime.h"
}

#include "account_state.hpp"

#include <cstring>
#include <new>
#include <string>

namespace dusk::ra::core::protocol {
namespace {

void wipe(std::string& value) noexcept {
  volatile char* p = value.empty() ? nullptr : value.data();
  for (std::size_t i = 0; p && i < value.size(); ++i) p[i] = 0;
}
struct Wiped {
  std::string value;
  ~Wiped() { wipe(value); }
};

bool field(std::string_view form, std::string_view key, std::string_view value,
           std::size_t& count) noexcept {
  std::size_t at = 0;
  while (at < form.size()) {
    auto end = form.find('&', at);
    auto part = form.substr(at, end == std::string_view::npos ? form.size() - at : end - at);
    auto eq = part.find('=');
    if (part.empty() || eq == std::string_view::npos || eq == 0 ||
        part.find('=', eq + 1) != std::string_view::npos)
      return false;
    if (part.substr(0, eq) == key) {
      ++count;
      if (key != "u" && key != "t" && key != "v" &&
          part.substr(eq + 1) != value)
        return false;
    }
    if (end == std::string_view::npos) break;
    at = end + 1;
    if (at == form.size()) return false;
  }
  return true;
}

bool number(std::uint32_t value, std::string& out) {
  out = std::to_string(value);
  return true;
}
}  // namespace

ProtocolResult build_award_request(AwardRequestInput input,
                                   OwnedRequest& request) noexcept {
  if (input.account.username.size() < 1 ||
      input.account.username.size() > AccountRecord::kUsernameMax ||
      input.account.api_token.size() < 1 ||
      input.account.api_token.size() > AccountRecord::kTokenMax ||
      input.account.username.find('\0') != std::string_view::npos ||
      input.account.api_token.find('\0') != std::string_view::npos ||
      input.achievement_id == 0 || input.game.game_id != kAwardGameId ||
      input.game.game_hash != kAwardGameHash || request.valid())
    return ProtocolResult::InvalidArgument;
  try {
    Wiped user{std::string(input.account.username)};
    Wiped token{std::string(input.account.api_token)};
    Wiped hash{std::string(input.game.game_hash)};
    auto raw = std::unique_ptr<rc_api_request_t, RequestDeleter>(
        new (std::nothrow) rc_api_request_t{});
    if (!raw) return ProtocolResult::RequestBuildFailed;
    const rc_api_award_achievement_request_t params{
        user.value.c_str(), token.value.c_str(), input.achievement_id, kHardcore,
        hash.value.c_str(), input.seconds_since_unlock};
    if (rc_api_init_award_achievement_request(raw.get(), &params) != RC_OK)
      return ProtocolResult::RequestBuildFailed;
    const std::string_view post = raw->post_data ? raw->post_data : "";
    if (post.size() > kMaxAwardRequestBytes ||
        !valid_award_post_data(post, input.achievement_id,
                                input.seconds_since_unlock))
      return ProtocolResult::InvalidRequest;
    request.request_ = std::move(raw);
    request.initialized_ = true;
  } catch (...) {
    return ProtocolResult::RequestBuildFailed;
  }
  return ProtocolResult::Ok;
}

bool valid_award_post_data(std::string_view post, std::uint32_t achievement_id,
                           std::uint32_t seconds) noexcept {
  if (post.empty() || post.size() > kMaxAwardRequestBytes) return false;
  const std::string a = std::to_string(achievement_id);
  const std::string o = std::to_string(seconds);
  const std::string_view keys[] = {"r", "u", "t", "a", "h", "m", "v"};
  for (auto key : keys) {
    std::size_t count = 0;
    std::string expected_storage;
    if (key == "r") expected_storage = "awardachievement";
    else if (key == "h") expected_storage = "0";
    else if (key == "m") expected_storage = std::string(kAwardGameHash);
    else if (key == "a") expected_storage = a;
    const std::string_view expected = expected_storage;
    if (!field(post, key, expected, count) || count != 1) return false;
    if (key == "u" || key == "t") {
      std::size_t at = post.find(std::string(key) + "=");
      auto end = post.find('&', at);
      if (at == std::string_view::npos ||
          end == at + key.size() + 1) return false;
    }
    if (key == "v") {
      std::size_t at = post.find("v=");
      auto end = post.find('&', at);
      auto value = post.substr(at + 2, end == std::string_view::npos ? post.size() - at - 2 : end - at - 2);
      if (value.size() != 32) return false;
      for (char c : value)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
  }
  std::size_t o_count = 0;
  if (!field(post, "o", o, o_count) || (seconds == 0 ? o_count != 0 : o_count != 1))
    return false;
  std::size_t fields = 0;
  for (std::size_t at = 0; at < post.size(); ++fields) {
    auto end = post.find('&', at);
    at = end == std::string_view::npos ? post.size() : end + 1;
  }
  return fields == (seconds == 0 ? 7 : 8);
}

AwardResult parse_award_response(std::uint32_t expected, int status,
                                 std::string_view body,
                                 AwardResponse& output) noexcept {
  output = {};
  if (status == 408 || status == 425 || status == 429 || status >= 500)
    return output.result = AwardResult::Transient;
  if (status < 200 || status >= 300) return output.result = AwardResult::PermanentFailure;
  if (body.empty() || body.size() > kMaxAwardResponseBytes) return output.result;
  rc_api_award_achievement_response_t response{};
  const rc_api_server_response_t server{body.data(), body.size(), status};
  const int parse_result =
      rc_api_process_award_achievement_server_response(&response, &server);
  if (parse_result != RC_OK) {
    rc_api_destroy_award_achievement_response(&response);
    return output.result;
  }
  const bool already = response.response.error_message &&
      std::strncmp(response.response.error_message, "User already has", 16) == 0;
  const bool succeeded = response.response.succeeded != 0;
  output.new_player_score = response.new_player_score;
  output.new_player_score_softcore = response.new_player_score_softcore;
  output.achievements_remaining = response.achievements_remaining;
  if (already) output.result = AwardResult::AlreadyAwarded;
  else if (!succeeded) output.result = AwardResult::PermanentFailure;
  else if (response.awarded_achievement_id != expected)
    output.result = AwardResult::InvalidResponse;
  else output.result = AwardResult::Awarded;
  rc_api_destroy_award_achievement_response(&response);
  return output.result;
}
}  // namespace dusk::ra::core::protocol
