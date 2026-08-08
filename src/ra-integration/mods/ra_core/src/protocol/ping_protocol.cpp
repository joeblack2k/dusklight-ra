#include "protocol/ping_protocol.hpp"
extern "C" {
#include "rc_api_runtime.h"
}
#include "account_state.hpp"

#include <new>
#include <string>

namespace dusk::ra::core::protocol {
namespace {

void wipe(std::string& value) noexcept {
  volatile char* bytes = value.empty() ? nullptr : value.data();
  for (std::size_t i = 0; bytes && i < value.size(); ++i) bytes[i] = 0;
}

struct Wiped {
  std::string value;
  ~Wiped() { wipe(value); }
};

}  // namespace

ProtocolResult build_ping_request(PingRequestInput input,
                                  OwnedRequest& request) noexcept {
  if (input.account.username.empty() ||
      input.account.username.size() > AccountRecord::kUsernameMax ||
      input.account.api_token.empty() ||
      input.account.api_token.size() > AccountRecord::kTokenMax ||
      input.account.username.find('\0') != std::string_view::npos ||
      input.account.api_token.find('\0') != std::string_view::npos ||
      input.game.game_id != kPingGameId ||
      input.game.game_hash != kPingGameHash ||
      !input.rich_presence.empty() || input.hardcore || request.valid())
    return ProtocolResult::InvalidArgument;

  try {
    Wiped username{std::string(input.account.username)};
    Wiped token{std::string(input.account.api_token)};
    Wiped hash{std::string(input.game.game_hash)};
    auto raw = std::unique_ptr<rc_api_request_t, RequestDeleter>(
        new (std::nothrow) rc_api_request_t{});
    if (!raw) return ProtocolResult::RequestBuildFailed;

    const rc_api_ping_request_t params{
        username.value.c_str(), token.value.c_str(), input.game.game_id,
        nullptr, hash.value.c_str(), kHardcore};
    if (rc_api_init_ping_request(raw.get(), &params) != RC_OK)
      return ProtocolResult::RequestBuildFailed;

    const std::string_view post = raw->post_data ? raw->post_data : "";
    if (!valid_ping_post_data(post)) return ProtocolResult::InvalidRequest;
    request.request_ = std::move(raw);
    request.initialized_ = true;
  } catch (...) {
    return ProtocolResult::RequestBuildFailed;
  }
  return ProtocolResult::Ok;
}

bool valid_ping_post_data(std::string_view post) noexcept {
  if (post.empty() || post.size() > kMaxPingRequestBytes ||
      post.find('\0') != std::string_view::npos)
    return false;

  std::size_t counts[6] = {};
  std::size_t at = 0;
  while (at < post.size()) {
    const auto end = post.find('&', at);
    const auto part = post.substr(
        at, end == std::string_view::npos ? post.size() - at : end - at);
    const auto eq = part.find('=');
    if (part.empty() || eq == std::string_view::npos || eq == 0 ||
        eq != part.rfind('='))
      return false;

    const auto key = part.substr(0, eq);
    const auto value = part.substr(eq + 1);
    const std::size_t index =
        key == "r"   ? 0
        : key == "u" ? 1
        : key == "t" ? 2
        : key == "g" ? 3
        : key == "h" ? 4
        : key == "x" ? 5
                     : 6;
    if (index == 6 || ++counts[index] != 1) return false;
    if (key == "r" && value != "ping") return false;
    if ((key == "u" || key == "t") && value.empty()) return false;
    if (key == "g" && value != "3934") return false;
    if (key == "h" && value != "0") return false;
    if (key == "x" && value != kPingGameHash) return false;

    if (end == std::string_view::npos) break;
    at = end + 1;
    if (at == post.size()) return false;
  }

  for (const std::size_t count : counts)
    if (count != 1) return false;
  return true;
}

PingResult parse_ping_response(int status, std::string_view body,
                               PingResponse& output) noexcept {
  output = {};
  if (status == 408 || status == 425 || status == 429 ||
      (status >= 500 && status <= 599))
    return output.result = PingResult::Transient;
  if (status < 200 || status >= 300)
    return output.result = PingResult::PermanentFailure;
  if (body.empty() || body.size() > kMaxPingResponseBytes ||
      body.find('\0') != std::string_view::npos)
    return output.result;

  rc_api_ping_response_t response{};
  struct Guard {
    rc_api_ping_response_t* response;
    ~Guard() { rc_api_destroy_ping_response(response); }
  } guard{&response};
  const rc_api_server_response_t server{body.data(), body.size(), status};
  if (rc_api_process_ping_server_response(&response, &server) != RC_OK)
    return output.result;
  return output.result = response.response.succeeded
                             ? PingResult::Accepted
                             : PingResult::Rejected;
}

}  // namespace dusk::ra::core::protocol
