#include "protocol/rcheevos_protocol.hpp"

extern "C" {
#include "rc_api_user.h"
}

#include <algorithm>
#include <cstring>
#include <new>
#include <string>
#include <utility>

namespace dusk::ra::core::protocol {
namespace {

void wipe_buffer(rc_buffer_t& buffer) noexcept {
  for (rc_buffer_chunk_t* chunk = &buffer.chunk; chunk; chunk = chunk->next) {
    const std::uintptr_t start = reinterpret_cast<std::uintptr_t>(chunk->start);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(chunk->end);
    if (start == 0 || end <= start) continue;
    volatile std::uint8_t* cursor = chunk->start;
    for (const std::uint8_t* limit = chunk->end; cursor < limit; ++cursor)
      *cursor = 0;
  }
}

void wipe_string(std::string& value) noexcept {
  volatile char* cursor = value.empty() ? nullptr : &value[0];
  for (std::size_t index = 0; cursor && index < value.size(); ++index)
    cursor[index] = 0;
}

struct WipedString {
  std::string value;
  ~WipedString() { wipe_string(value); }
};

bool has_exactly_one(std::string_view post_data, std::string_view key,
                     std::string_view expected_value) noexcept {
  std::size_t count = 0;
  std::size_t cursor = 0;
  if (post_data.empty() || post_data.back() == '&') return false;
  while (cursor < post_data.size()) {
    const std::size_t end = post_data.find('&', cursor);
    const std::string_view field = post_data.substr(
        cursor, end == std::string_view::npos ? post_data.size() - cursor : end - cursor);
    const std::size_t equals = field.find('=');
    if (field.empty() || equals == std::string_view::npos || equals == 0) return false;
    const std::string_view field_key = field.substr(0, equals);
    const std::string_view field_value = field.substr(equals + 1);
    if (field_key == key) {
      ++count;
      if (field_value != expected_value) return false;
    }
    if (end == std::string_view::npos) break;
    cursor = end + 1;
  }
  return count == 1;
}

struct ParsedResponse {
  rc_api_start_session_response_t value {};
  bool initialized = false;

  ~ParsedResponse() {
    if (initialized) rc_api_destroy_start_session_response(&value);
  }
};

}  // namespace

void RequestDeleter::operator()(rc_api_request_t* request) const noexcept {
  if (!request) return;
  wipe_buffer(request->buffer);
  rc_api_destroy_request(request);
  delete request;
}

OwnedRequest::~OwnedRequest() = default;

bool OwnedRequest::valid() const noexcept {
  return initialized_ && request_;
}

std::string_view OwnedRequest::url() const noexcept {
  return valid() && request_->url ? request_->url : std::string_view{};
}

std::string_view OwnedRequest::post_data() const noexcept {
  return valid() && request_->post_data ? request_->post_data : std::string_view{};
}

bool valid_start_session_post_data(std::string_view post_data) noexcept {
  return has_exactly_one(post_data, "r", "startsession") &&
         has_exactly_one(post_data, "h", "0");
}

ProtocolResult build_start_session_request(AccountView account, GameView game,
                                           OwnedRequest& request) noexcept {
  if (account.username.empty() || account.api_token.empty() || game.game_id == 0 ||
      game.game_hash.empty() || request.valid())
    return ProtocolResult::InvalidArgument;

  auto raw_request = std::unique_ptr<rc_api_request_t, RequestDeleter>(
      new (std::nothrow) rc_api_request_t{});
  if (!raw_request) return ProtocolResult::RequestBuildFailed;

  try {
    WipedString username{std::string(account.username)};
    WipedString api_token{std::string(account.api_token)};
    WipedString game_hash{std::string(game.game_hash)};
    const rc_api_start_session_request_t parameters{
        username.value.c_str(), api_token.value.c_str(), game.game_id, game_hash.value.c_str(),
        kHardcore};

    const int result = rc_api_init_start_session_request(raw_request.get(), &parameters);
    if (result != RC_OK) return ProtocolResult::RequestBuildFailed;
    if (!valid_start_session_post_data(raw_request->post_data ? raw_request->post_data
                                                              : std::string_view{}))
      return ProtocolResult::InvalidRequest;

    request.request_ = std::move(raw_request);
    request.initialized_ = true;
  } catch (...) {
    return ProtocolResult::RequestBuildFailed;
  }

  return ProtocolResult::Ok;
}

ProtocolResult parse_start_session_response(int http_status, std::string_view body,
                                            StartSessionData& data) noexcept {
  data.remote_unlocks.clear();
  if (http_status < 200 || http_status >= 300 || body.empty() ||
      body.size() > kMaxStartSessionResponseBytes)
    return ProtocolResult::InvalidResponse;

  ParsedResponse response;
  response.initialized = true;
  const rc_api_server_response_t server_response{
      body.data(), body.size(), http_status};
  const int result =
      rc_api_process_start_session_server_response(&response.value, &server_response);
  if (result != RC_OK || response.value.response.succeeded == 0)
    return ProtocolResult::InvalidResponse;

  try {
    data.remote_unlocks.reserve(static_cast<std::size_t>(response.value.num_unlocks) +
                                response.value.num_hardcore_unlocks);
    for (std::uint32_t index = 0; index < response.value.num_unlocks; ++index)
      data.remote_unlocks.push_back(response.value.unlocks[index].achievement_id);
    for (std::uint32_t index = 0; index < response.value.num_hardcore_unlocks; ++index)
      data.remote_unlocks.push_back(response.value.hardcore_unlocks[index].achievement_id);
    std::sort(data.remote_unlocks.begin(), data.remote_unlocks.end());
    data.remote_unlocks.erase(
        std::unique(data.remote_unlocks.begin(), data.remote_unlocks.end()),
        data.remote_unlocks.end());
  } catch (...) {
    data.remote_unlocks.clear();
    return ProtocolResult::InvalidResponse;
  }
  return ProtocolResult::Ok;
}

}  // namespace dusk::ra::core::protocol
