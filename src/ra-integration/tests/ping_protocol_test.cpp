#include "account_state.hpp"
#include "protocol/ping_protocol.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

using namespace dusk::ra::core;
using namespace dusk::ra::core::protocol;

namespace {

#define CHECK(...)                                                           \
  do {                                                                       \
    if (!(__VA_ARGS__)) {                                                    \
      std::fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__,       \
                   #__VA_ARGS__);                                            \
      std::abort();                                                          \
    }                                                                        \
  } while (false)

PingRequestInput valid_input(std::string_view username = "user",
                             std::string_view token = "token") {
  return {{username, token},
          {kPingGameId, kPingGameHash},
          {},
          false};
}

void request_validation() {
  OwnedRequest request;
  CHECK(build_ping_request(valid_input(), request) == ProtocolResult::Ok);
  CHECK(request.valid());
  CHECK(request.url() == "https://retroachievements.org/dorequest.php");
  CHECK(valid_ping_post_data(request.post_data()));

  const std::string body(request.post_data());
  CHECK(body.find("r=ping") != std::string::npos);
  CHECK(body.find("g=3934") != std::string::npos);
  CHECK(body.find("h=0") != std::string::npos);
  CHECK(body.find(std::string("x=") + std::string(kPingGameHash)) !=
         std::string::npos);
  CHECK(body.find("m=") == std::string::npos);
  CHECK(body.find("rp=") == std::string::npos);

  OwnedRequest output;
  CHECK(build_ping_request(valid_input("", "token"), output) ==
         ProtocolResult::InvalidArgument);
  CHECK(build_ping_request(valid_input("user", ""), output) ==
         ProtocolResult::InvalidArgument);

  const std::string long_user(AccountRecord::kUsernameMax + 1, 'u');
  const std::string long_token(AccountRecord::kTokenMax + 1, 't');
  CHECK(build_ping_request(valid_input(long_user, "token"), output) ==
         ProtocolResult::InvalidArgument);
  CHECK(build_ping_request(valid_input("user", long_token), output) ==
         ProtocolResult::InvalidArgument);

  const std::string nul_user("us\0er", 5);
  const std::string nul_token("to\0ken", 6);
  CHECK(build_ping_request(valid_input(nul_user, "token"), output) ==
         ProtocolResult::InvalidArgument);
  CHECK(build_ping_request(valid_input("user", nul_token), output) ==
         ProtocolResult::InvalidArgument);

  auto input = valid_input();
  input.game.game_id = kPingGameId + 1;
  CHECK(build_ping_request(input, output) == ProtocolResult::InvalidArgument);
  input = valid_input();
  input.game.game_hash = "00000000000000000000000000000000";
  CHECK(build_ping_request(input, output) == ProtocolResult::InvalidArgument);
  input = valid_input();
  input.hardcore = true;
  CHECK(build_ping_request(input, output) == ProtocolResult::InvalidArgument);
  input = valid_input();
  input.rich_presence = "Not yet reliable";
  CHECK(build_ping_request(input, output) == ProtocolResult::InvalidArgument);
  CHECK(build_ping_request(valid_input(), request) ==
         ProtocolResult::InvalidArgument);
}

void post_data_validation() {
  const std::string valid =
      std::string("r=ping&u=user&t=token&g=3934&h=0&x=") +
      std::string(kPingGameHash);
  CHECK(valid_ping_post_data(valid));
  CHECK(!valid_ping_post_data(""));
  CHECK(!valid_ping_post_data(valid + "&m=rich"));
  CHECK(!valid_ping_post_data(valid + "&rp=rich"));
  CHECK(!valid_ping_post_data(valid + "&r=ping"));
  CHECK(!valid_ping_post_data("r=ping&u=&t=token&g=3934&h=0&x=" +
                               std::string(kPingGameHash)));
  CHECK(!valid_ping_post_data("r=ping&u=user&t=&g=3934&h=0&x=" +
                               std::string(kPingGameHash)));
  CHECK(!valid_ping_post_data("r=ping&u=user&t=token&g=3935&h=0&x=" +
                               std::string(kPingGameHash)));
  CHECK(!valid_ping_post_data("r=ping&u=user&t=token&g=3934&h=1&x=" +
                               std::string(kPingGameHash)));
  CHECK(!valid_ping_post_data(
      "r=ping&u=user&t=token&g=3934&h=0&x=bad"));
  CHECK(!valid_ping_post_data("r=ping&u=user&t=token&g=3934&h=0"));
  CHECK(!valid_ping_post_data("r=ping&u=user&t=token&g=3934&h=0&x"));
  CHECK(!valid_ping_post_data(valid + "&"));

  std::string with_nul = valid;
  with_nul.push_back('\0');
  CHECK(!valid_ping_post_data(
      std::string_view(with_nul.data(), with_nul.size())));
  CHECK(!valid_ping_post_data(std::string(kMaxPingRequestBytes + 1, 'x')));
}

void response_validation() {
  PingResponse response;
  for (const int status : {408, 425, 429, 500, 599})
    CHECK(parse_ping_response(status, "x", response) ==
           PingResult::Transient);
  for (const int status : {0, 199, 300, 401, 404, 600})
    CHECK(parse_ping_response(status, "x", response) ==
           PingResult::PermanentFailure);

  CHECK(parse_ping_response(200, R"({"Success":true})", response) ==
         PingResult::Accepted);
  CHECK(parse_ping_response(
             200, R"({"Success":false,"Error":"Authentication failed"})",
             response) == PingResult::Rejected);
  CHECK(parse_ping_response(200, "", response) ==
         PingResult::InvalidResponse);
  CHECK(parse_ping_response(200, "not-json", response) ==
         PingResult::InvalidResponse);

  const std::string with_nul("x\0y", 3);
  CHECK(parse_ping_response(
             200, std::string_view(with_nul.data(), with_nul.size()),
             response) == PingResult::InvalidResponse);
  CHECK(parse_ping_response(200,
                             std::string(kMaxPingResponseBytes + 1, 'x'),
                             response) == PingResult::InvalidResponse);
}

}  // namespace

int main() {
  request_validation();
  post_data_validation();
  response_validation();
  return 0;
}
