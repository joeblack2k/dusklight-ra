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
  if (achievement_id == 0 || post.empty() || post.size() > kMaxAwardRequestBytes ||
      post.find('\0') != std::string_view::npos)
    return false;
  std::size_t counts[8] = {};
  const std::string expected_id = std::to_string(achievement_id);
  const std::string expected_seconds = std::to_string(seconds);
  std::size_t at = 0;
  while (at < post.size()) {
    const auto end = post.find('&', at);
    const auto part = post.substr(at, end == std::string_view::npos
                                           ? post.size() - at : end - at);
    const auto eq = part.find('=');
    if (part.empty() || eq == std::string_view::npos || eq == 0 ||
        eq != part.rfind('=')) return false;
    const auto key = part.substr(0, eq);
    const auto value = part.substr(eq + 1);
    std::size_t index = key == "r" ? 0 : key == "u" ? 1 : key == "t" ? 2 :
                        key == "a" ? 3 : key == "h" ? 4 : key == "m" ? 5 :
                        key == "v" ? 6 : key == "o" ? 7 : 8;
    if (index == 8 || ++counts[index] != 1) return false;
    if ((key == "u" || key == "t" || key == "v") && value.empty()) return false;
    if (key == "r" && value != "awardachievement") return false;
    if (key == "a" && value != expected_id) return false;
    if (key == "h" && value != "0") return false;
    if (key == "m" && value != kAwardGameHash) return false;
    if (key == "o" && value != expected_seconds) return false;
    if (key == "v") {
      if (value.size() != 32) return false;
      for (const char c : value)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    if (end == std::string_view::npos) break;
    at = end + 1;
    if (at == post.size()) return false;
  }
  for (std::size_t i = 0; i != 7; ++i)
    if (counts[i] != 1) return false;
  return counts[7] == (seconds == 0 ? 0U : 1U);
}

AwardResult parse_award_response(std::uint32_t expected, int status,
                                 std::string_view body,
                                 AwardResponse& output) noexcept {
  output = {};
  if (expected == 0) return output.result;
  if (status == 408 || status == 425 || status == 429 ||
      (status >= 500 && status <= 599))
    return output.result = AwardResult::Transient;
  if (status < 200 || status >= 300) return output.result = AwardResult::PermanentFailure;
  if (body.empty() || body.size() > kMaxAwardResponseBytes ||
      body.find('\0') != std::string_view::npos) return output.result;
  rc_api_award_achievement_response_t response{};
  struct Guard {
    rc_api_award_achievement_response_t* response;
    ~Guard() { rc_api_destroy_award_achievement_response(response); }
  } guard{&response};
  const rc_api_server_response_t server{body.data(), body.size(), status};
  const int parse_result =
      rc_api_process_award_achievement_server_response(&response, &server);
  if (parse_result != RC_OK) return output.result;
  const bool already = response.response.error_message &&
      std::strncmp(response.response.error_message, "User already has", 16) == 0;
  const bool succeeded = response.response.succeeded != 0;
  output.new_player_score = response.new_player_score;
  output.new_player_score_softcore = response.new_player_score_softcore;
  output.achievements_remaining = response.achievements_remaining;
  if (already && succeeded && response.awarded_achievement_id == 0)
    output.result = AwardResult::AlreadyAwarded;
  else if (already)
    output.result = AwardResult::InvalidResponse;
  else if (!succeeded) output.result = AwardResult::PermanentFailure;
  else if (response.awarded_achievement_id != expected)
    output.result = AwardResult::InvalidResponse;
  else output.result = AwardResult::Awarded;
  return output.result;
}
}  // namespace dusk::ra::core::protocol
