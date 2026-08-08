#include "protocol/login_protocol.hpp"
#include "mods/svc/http.h"

#include <cstdio>
#include <cstring>
#include <string>

using dusk::ra::core::AccountRecord;
using namespace dusk::ra::core::protocol;

namespace {
int check_failures = 0;

void check(bool value, const char* expression, int line) {
  if (!value) {
    std::fprintf(stderr, "CHECK failed at line %d: %s\n", line, expression);
    ++check_failures;
  }
}

#define CHECK(value) check((value), #value, __LINE__)

std::string text(const std::uint8_t* data, std::size_t size) {
  return {reinterpret_cast<const char*>(data), size};
}

void assert_cleared(const AccountRecord& account) {
  CHECK(account.username_size == 0);
  CHECK(account.display_name_size == 0);
  CHECK(account.token_size == 0);
}
}  // namespace

int main() {
  CHECK(valid_login_post_data("r=login2&u=user&p=pass"));
  CHECK(!valid_login_post_data("r=login2&u=user&p=pass&x=ok"));
  CHECK(!valid_login_post_data("r=login2evil&u=user&p=pass"));
  for (const char* value : {"r=login2&r=login2&u=user&p=pass",
                            "r=login2&u=a&u=b&p=pass",
                            "r=login2&u=user&p=a&p=b",
                            "u=user&p=pass",
                            "r=&u=user&p=pass",
                            "r=login2&u=&p=pass",
                            "r=login2&u=user&p=",
                            "r=login2&u=user&p=pass&t=x",
                            "r=login2&u=user&p=pass&bad",
                            "r=login2&u=user&p=pass&"})
    CHECK(!valid_login_post_data(value));

  OwnedRequest request;
  CHECK(build_login_request("synthetic-user", "synthetic-password", request) ==
         ProtocolResult::Ok);
  CHECK(request.url().size() <= HTTP_URL_MAX_SIZE);
  CHECK(valid_login_post_data(request.post_data()));
  CHECK(build_login_request("again", "again", request) == ProtocolResult::InvalidArgument);

  OwnedRequest empty_user;
  CHECK(build_login_request("", "x", empty_user) == ProtocolResult::InvalidArgument);
  OwnedRequest empty_password;
  CHECK(build_login_request("x", "", empty_password) == ProtocolResult::InvalidArgument);
  std::string max(256, 'x');
  OwnedRequest max_request;
  CHECK(build_login_request(max, max, max_request) == ProtocolResult::Ok);
  std::string too_large(257, 'x');
  OwnedRequest too_large_request;
  CHECK(build_login_request(too_large, "x", too_large_request) ==
         ProtocolResult::InvalidArgument);
  OwnedRequest too_large_password_request;
  CHECK(build_login_request("x", too_large, too_large_password_request) ==
         ProtocolResult::InvalidArgument);
  std::string nul{"x\0y", 3};
  OwnedRequest nul_request;
  CHECK(build_login_request(nul, "x", nul_request) == ProtocolResult::InvalidArgument);
  OwnedRequest nul_password_request;
  CHECK(build_login_request("x", nul, nul_password_request) ==
         ProtocolResult::InvalidArgument);

  AccountRecord account;
  CHECK(parse_login_response(
             200, R"({"Success":true,"User":"ExactUser","Token":"ExactToken"})", account) ==
         ProtocolResult::Ok);
  CHECK(text(account.username.data(), account.username_size) == "ExactUser");
  CHECK(text(account.display_name.data(), account.display_name_size) == "ExactUser");
  CHECK(text(account.token.data(), account.token_size) == "ExactToken");

  CHECK(parse_login_response(200, R"({"Success":false,"Error":"Rejected"})", account) ==
         ProtocolResult::Rejected);
  assert_cleared(account);

  const std::string oversized_user(257, 'u');
  const std::string oversized_token(513, 't');
  const std::string invalid_utf8{"\xc0\xaf", 2};
  const std::string failures[] = {
      "{",
      R"({"Success":true})",
      R"({"Success":true,"User":"","Token":"t"})",
      R"({"Success":true,"User":"u","Token":""})",
      R"({"Success":true,"User":")" + oversized_user + R"(","Token":"t"})",
      R"({"Success":true,"User":"u","Token":")" + oversized_token + R"("})",
      R"({"Success":true,"User":")" + invalid_utf8 + R"(","Token":"t"})",
      std::string{R"({"Success":true,"User":"u","Token":"t"})"} + '\0',
  };
  for (std::size_t i = 0; i < std::size(failures); ++i) {
    const std::string& body = failures[i];
    std::memset(account.username.data(), 0xff, account.username.size());
    const ProtocolResult result = parse_login_response(200, body, account);
    if (result != ProtocolResult::InvalidResponse)
      std::fprintf(stderr, "malformed response case %zu returned %d\n", i,
                   static_cast<int>(result));
    CHECK(result == ProtocolResult::InvalidResponse);
    assert_cleared(account);
  }
  const std::string oversized_response(kMaxLoginResponseBytes + 1, 'x');
  CHECK(parse_login_response(200, oversized_response, account) ==
         ProtocolResult::InvalidResponse);
  assert_cleared(account);
  CHECK(parse_login_response(199, "{}", account) == ProtocolResult::InvalidResponse);
  assert_cleared(account);
  CHECK(parse_login_response(300, "{}", account) == ProtocolResult::InvalidResponse);
  assert_cleared(account);
  CHECK(parse_login_response(500, "{}", account) == ProtocolResult::InvalidResponse);
  assert_cleared(account);
  CHECK(parse_login_response(200, "", account) == ProtocolResult::InvalidResponse);
  assert_cleared(account);
  return check_failures == 0 ? 0 : 1;
}
