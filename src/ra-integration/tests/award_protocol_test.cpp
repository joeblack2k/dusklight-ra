#include "protocol/award_protocol.hpp"

#include <cassert>
#include <cstdint>
#include <limits>
#include <string>

using namespace dusk::ra::core::protocol;

namespace {
constexpr std::uint32_t id = 123;
const std::string hash(kAwardGameHash);
const std::string v = "0123456789abcdef0123456789abcdef";

std::string form(std::uint32_t seconds = 0) {
  return "r=awardachievement&u=user&t=token&a=123&h=0&m=" + hash +
         "&v=" + v + (seconds ? "&o=" + std::to_string(seconds) : "");
}

void check_request_boundaries() {
  for (auto seconds : {0U, 7U, std::numeric_limits<std::uint32_t>::max()}) {
    AwardRequestInput input{{"user", "token"}, {kAwardGameId, kAwardGameHash},
                            id, seconds};
    OwnedRequest request;
    assert(build_award_request(input, request) == ProtocolResult::Ok);
    assert(valid_award_post_data(request.post_data(), id, seconds));
    OwnedRequest moved(std::move(request));
    assert(!request.valid() && moved.valid());
    assert(valid_award_post_data(moved.post_data(), id, seconds));
  }
  for (std::size_t n : {0U, 1U, 256U, 257U}) {
    std::string s(n, 'x');
    AwardRequestInput input{{s, "token"}, {kAwardGameId, kAwardGameHash}, id, 0};
    OwnedRequest out;
    assert((n == 1 || n == 256) == (build_award_request(input, out) == ProtocolResult::Ok));
  }
  for (std::size_t n : {0U, 1U, 512U, 513U}) {
    std::string s(n, 'x');
    AwardRequestInput input{{"user", s}, {kAwardGameId, kAwardGameHash}, id, 0};
    OwnedRequest out;
    assert((n == 1 || n == 512) == (build_award_request(input, out) == ProtocolResult::Ok));
  }
  for (bool username : {true, false}) {
    std::string s("x\0y", 3);
    AwardRequestInput input{{username ? std::string_view(s) : "user",
                             username ? "token" : std::string_view(s)},
                            {kAwardGameId, kAwardGameHash}, id, 0};
    OwnedRequest out;
    assert(build_award_request(input, out) == ProtocolResult::InvalidArgument);
  }
  for (auto game : {GameView{0, kAwardGameHash},
                    GameView{kAwardGameId, ""},
                    GameView{kAwardGameId, "0D02D0C796D09D6DF9109FFBA0DCA877"},
                    GameView{kAwardGameId, "bad"}}) {
    OwnedRequest out;
    assert(build_award_request({{"user", "token"}, game, id, 0}, out) ==
           ProtocolResult::InvalidArgument);
  }
  OwnedRequest out;
  assert(build_award_request({{"user", "token"},
                              {kAwardGameId, kAwardGameHash}, 0, 0}, out) ==
         ProtocolResult::InvalidArgument);
  assert(build_award_request({{"user", "token"},
                              {kAwardGameId, kAwardGameHash}, id, 0}, out) ==
         ProtocolResult::Ok);
  assert(build_award_request({{"other", "token"},
                              {kAwardGameId, kAwardGameHash}, id, 0}, out) ==
         ProtocolResult::InvalidArgument);
}

void check_validator() {
  const std::string good = form();
  assert(valid_award_post_data(good, id, 0));
  for (const std::string& bad : {
           "u=user&t=token&a=123&h=0&m=" + hash + "&v=" + v,
           good + "&a=123", good + "&o=0", good + "&x=1",
           good + "&spectator=1", "r=awardachievement&&u=user&t=token&a=123&h=0&m=" + hash + "&v=" + v,
           "r==awardachievement&u=user&t=token&a=123&h=0&m=" + hash + "&v=" + v,
           "r=awardachievement&u=&t=token&a=123&h=0&m=" + hash + "&v=" + v,
           "r=awardachievement&u=user&t=token&a=0&h=0&m=" + hash + "&v=" + v,
           "r=awardachievement&u=user&t=token&a=123&h=1&m=" + hash + "&v=" + v,
           "r=awardachievement&u=user&t=token&a=123&h=0&m=" + hash + "&v=" + v + "0",
           "r=awardachievement&u=user&t=token&a=123&h=0&m=" + hash + "&v=0123456789ABCDEF0123456789abcdef"}) {
    assert(!valid_award_post_data(bad, id, 0));
  }
  std::string nul = good; nul[2] = '\0';
  assert(!valid_award_post_data(nul, id, 0));
  assert(!valid_award_post_data(std::string(4097, 'x'), id, 0));
  assert(!valid_award_post_data(good, 0, 0));
  assert(valid_award_post_data(form(7), id, 7));
  assert(!valid_award_post_data(form(7).replace(form(7).find("o=7"), 3, "o=8"), id, 7));
}

void check_responses() {
  static_assert(static_cast<int>(AwardResult::InvalidResponse) == 4);
  AwardResponse out{AwardResult::Awarded, 99, 88, 77};
  const std::string success =
      R"({"Success":1,"Score":12,"SoftcoreScore":8,"AchievementID":123,"AchievementsRemaining":4})";
  assert(parse_award_response(id, 200, success, out) == AwardResult::Awarded);
  assert(out.new_player_score == 12 && out.new_player_score_softcore == 8 &&
         out.achievements_remaining == 4);
  assert(parse_award_response(id, 200, R"({"Success":1,"AchievementID":124})", out) ==
         AwardResult::InvalidResponse);
  assert(parse_award_response(id, 200, R"({"Success":1})", out) == AwardResult::InvalidResponse);
  assert(parse_award_response(id, 200, R"({"Success":false,"Error":"User already has this achievement awarded."})", out) ==
         AwardResult::AlreadyAwarded);
  for (const char* error : {"Authentication failed", "Invalid achievement"})
    assert(parse_award_response(id, 200,
                                std::string(R"({"Success":false,"Error":")") +
                                    error + R"("})",
                                out) == AwardResult::PermanentFailure);
  assert(parse_award_response(id, 200, R"({"Success":true,"Error":"User already has this achievement awarded.","AchievementID":123})", out) ==
         AwardResult::InvalidResponse);
  for (const char* body : {"{}", "{", "", R"({"Success":false,"Error":"bad"})"})
    assert(parse_award_response(id, 200, body, out) != AwardResult::Awarded);
  std::string nul("{\"Success\":1,\0}", 15); assert(parse_award_response(id, 200, nul, out) == AwardResult::InvalidResponse);
  assert(parse_award_response(0, 200, success, out) == AwardResult::InvalidResponse);
  assert(parse_award_response(id, 200, std::string(65537, 'x'), out) == AwardResult::InvalidResponse);
  for (int status : {408, 425, 429, 500, 599})
    assert(parse_award_response(id, status, "x", out) == AwardResult::Transient);
  for (int status : {400, 401, 404, 499, 600})
    assert(parse_award_response(id, status, "x", out) == AwardResult::PermanentFailure);
  assert(out.new_player_score == 0 && out.achievements_remaining == 0);
}
}  // namespace

int main() {
  check_request_boundaries();
  check_validator();
  check_responses();
  return 0;
}
