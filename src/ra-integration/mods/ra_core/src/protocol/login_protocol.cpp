#include "protocol/login_protocol.hpp"
#include "mods/svc/http.h"

extern "C" {
#include "rc_api_user.h"
}

#include <cstring>
#include <algorithm>
#include <new>
#include <string>
#include <string_view>

namespace dusk::ra::core::protocol {
namespace {
void wipe_buffer(rc_buffer_t& buffer) noexcept {
  for (rc_buffer_chunk_t* chunk = &buffer.chunk; chunk; chunk = chunk->next) {
    const auto start = reinterpret_cast<std::uintptr_t>(chunk->start);
    const auto end = reinterpret_cast<std::uintptr_t>(chunk->end);
    if (start == 0 || end <= start) continue;
    volatile std::uint8_t* cursor = chunk->start;
    for (const std::uint8_t* limit = chunk->end; cursor < limit; ++cursor)
      *cursor = 0;
  }
}

void wipe_string(std::string& value) noexcept {
  volatile char* cursor = value.empty() ? nullptr : &value[0];
  for (std::size_t i = 0; cursor && i < value.size(); ++i) cursor[i] = 0;
}

struct Secret {
  std::string value;
  ~Secret() { wipe_string(value); }
};

struct ParsedResponse {
  rc_api_login_response_t value{};
  bool initialized = false;

  ~ParsedResponse() {
    if (initialized) {
      wipe_buffer(value.response.buffer);
      rc_api_destroy_login_response(&value);
    }
  }
};

bool valid_text(const char* value, std::size_t max) noexcept {
  if (!value) return false;
  const auto size = std::strlen(value);
  if (size == 0 || size > max) return false;
  for (std::size_t i = 0; i < size;) {
    const unsigned char c = static_cast<unsigned char>(value[i]);
    std::size_t n = 0; std::uint32_t cp = 0;
    if (c <= 0x7f) { if (!c) return false; ++i; continue; }
    if (c >= 0xc2 && c <= 0xdf) { n=1; cp=c&31; }
    else if (c >= 0xe0 && c <= 0xef) { n=2; cp=c&15; }
    else if (c >= 0xf0 && c <= 0xf4) { n=3; cp=c&7; }
    else return false;
    if (i + n >= size) return false;
    for (std::size_t j=1;j<=n;++j) { const unsigned char d=value[i+j]; if ((d&0xc0)!=0x80) return false; cp=(cp<<6)|(d&63); }
    if ((n==2&&cp<0x800)||(n==3&&cp<0x10000)||(cp>=0xd800&&cp<=0xdfff)||cp>0x10ffff) return false;
    i += n + 1;
  }
  return true;
}

bool valid_login_fields(std::string_view body) noexcept {
  std::size_t r_count = 0;
  std::size_t user_count = 0;
  std::size_t password_count = 0;
  if (body.empty() || body.back() == '&') return false;

  std::size_t cursor = 0;
  while (cursor < body.size()) {
    const std::size_t end = body.find('&', cursor);
    const std::string_view field =
        body.substr(cursor, end == std::string_view::npos ? body.size() - cursor
                                                           : end - cursor);
    const std::size_t equals = field.find('=');
    if (field.empty() || equals == std::string_view::npos || equals == 0 ||
        field.find('=', equals + 1) != std::string_view::npos)
      return false;

    const std::string_view key = field.substr(0, equals);
    const std::string_view value = field.substr(equals + 1);
    if (key == "r") {
      ++r_count;
      if (value != "login2") return false;
    } else if (key == "u") {
      ++user_count;
      if (value.empty()) return false;
    } else if (key == "p") {
      ++password_count;
      if (value.empty()) return false;
    } else {
      return false;
    }

    if (end == std::string_view::npos) break;
    cursor = end + 1;
  }
  return r_count == 1 && user_count == 1 && password_count == 1;
}
}

bool valid_login_post_data(std::string_view body) noexcept {
  return body.size() <= HTTP_REQUEST_BODY_MAX_SIZE && body.find('\0') == std::string_view::npos &&
         valid_login_fields(body);
}

ProtocolResult build_login_request(std::string_view username, std::string_view password,
                                   OwnedRequest& request) noexcept {
  if (request.valid() || username.empty() || password.empty() || username.size() > 256 ||
      password.size() > 256 || username.find('\0') != std::string_view::npos ||
      password.find('\0') != std::string_view::npos)
    return ProtocolResult::InvalidArgument;
  try {
    Secret u{std::string(username)}, p{std::string(password)};
    auto raw = std::unique_ptr<rc_api_request_t, RequestDeleter>(new (std::nothrow) rc_api_request_t{});
    if (!raw) return ProtocolResult::RequestBuildFailed;
    rc_api_login_request_t in{u.value.c_str(), nullptr, p.value.c_str()};
    if (rc_api_init_login_request(raw.get(), &in) != RC_OK) return ProtocolResult::RequestBuildFailed;
    const std::string_view url = raw->url ? raw->url : "";
    if (url.size() < 8 || url.size() > HTTP_URL_MAX_SIZE ||
        url.substr(0, 8) != "https://" ||
        !std::all_of(url.begin(), url.end(), [](unsigned char c) {
          return c >= 0x21 && c <= 0x7e;
        }) ||
        !valid_login_post_data(raw->post_data ? raw->post_data : ""))
      return ProtocolResult::InvalidRequest;
    request.request_ = std::move(raw);
    request.initialized_ = true;
    return ProtocolResult::Ok;
  } catch (...) { return ProtocolResult::RequestBuildFailed; }
}

ProtocolResult parse_login_response(int status, std::string_view body, AccountRecord& output) noexcept {
  output.clear();
  if (status < 200 || status >= 300 || body.empty() || body.size() > kMaxLoginResponseBytes ||
      body.find('\0') != std::string_view::npos)
    return ProtocolResult::InvalidResponse;
  ParsedResponse parsed;
  parsed.initialized = true;
  const rc_api_server_response_t server{body.data(), body.size(), status};
  const int result = rc_api_process_login_server_response(&parsed.value, &server);
  if (result != RC_OK) return ProtocolResult::InvalidResponse;
  if (parsed.value.response.succeeded == 0) return ProtocolResult::Rejected;
  if (!valid_text(parsed.value.username, 256) ||
      !valid_text(parsed.value.display_name, 256) || !valid_text(parsed.value.api_token, 512))
    return ProtocolResult::InvalidResponse;

  output.username_size = static_cast<std::uint16_t>(std::strlen(parsed.value.username));
  output.display_name_size = static_cast<std::uint16_t>(std::strlen(parsed.value.display_name));
  output.token_size = static_cast<std::uint16_t>(std::strlen(parsed.value.api_token));
  std::memcpy(output.username.data(), parsed.value.username, output.username_size);
  std::memcpy(output.display_name.data(), parsed.value.display_name, output.display_name_size);
  std::memcpy(output.token.data(), parsed.value.api_token, output.token_size);
  return ProtocolResult::Ok;
}
}  // namespace dusk::ra::core::protocol
