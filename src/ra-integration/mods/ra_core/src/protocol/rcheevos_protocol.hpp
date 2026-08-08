#pragma once

#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

extern "C" {
struct rc_api_request_t;
}

namespace dusk::ra::core::protocol {

inline constexpr std::uint32_t kHardcore = 0;
static_assert(kHardcore == 0);
inline constexpr std::size_t kMaxStartSessionResponseBytes = 1024U * 1024U;

struct AccountView {
  std::string_view username;
  std::string_view api_token;
};

struct GameView {
  std::uint32_t game_id = 0;
  std::string_view game_hash;
};

struct StartSessionData {
  std::vector<std::uint32_t> remote_unlocks;
};

enum class ProtocolResult {
  Ok,
  InvalidArgument,
  RequestBuildFailed,
  InvalidRequest,
  Rejected,
  InvalidResponse,
};

struct RequestDeleter {
  void operator()(rc_api_request_t* request) const noexcept;
};

class OwnedRequest {
 public:
  OwnedRequest() noexcept = default;
  ~OwnedRequest();
  OwnedRequest(const OwnedRequest&) = delete;
  OwnedRequest& operator=(const OwnedRequest&) = delete;
  OwnedRequest(OwnedRequest&&) noexcept = default;
  OwnedRequest& operator=(OwnedRequest&&) noexcept = default;

  bool valid() const noexcept;
  std::string_view url() const noexcept;
  std::string_view post_data() const noexcept;

 private:
  friend ProtocolResult build_award_request(struct AwardRequestInput input,
                                            OwnedRequest& request) noexcept;
  friend ProtocolResult build_start_session_request(AccountView account, GameView game,
                                                    OwnedRequest& request) noexcept;
  friend ProtocolResult build_login_request(std::string_view username, std::string_view password,
                                            OwnedRequest& request) noexcept;
  friend ProtocolResult build_ping_request(struct PingRequestInput, OwnedRequest&) noexcept;

  std::unique_ptr<rc_api_request_t, RequestDeleter> request_;
  bool initialized_ = false;
};

ProtocolResult build_start_session_request(AccountView account, GameView game,
                                           OwnedRequest& request) noexcept;
bool valid_start_session_post_data(std::string_view post_data) noexcept;
ProtocolResult parse_start_session_response(int http_status, std::string_view body,
                                            StartSessionData& data) noexcept;

}  // namespace dusk::ra::core::protocol
