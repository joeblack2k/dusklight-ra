#include "protocol/award_protocol.hpp"

#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <utility>

using namespace dusk::ra::core::protocol;

namespace {
constexpr std::uint32_t id = 123;
const std::string hash(kAwardGameHash);
const std::string v = "0123456789abcdef0123456789abcdef";

struct Harness {
  int failures = 0;
  int checks = 0;
  int groups = 0;

  void check(bool condition, const char* label, int line) {
    ++checks;
    if (!condition) {
      ++failures;
      std::fprintf(stderr, "CHECK failed at line %d: %s\n", line, label);
    }
  }

  void group(const char* label, int count, int line) {
    ++groups;
    check(count > 0, label, line);
  }
};

#define CHECK(harness, condition, label) \
  (harness).check((condition), (label), __LINE__)

std::string form(std::uint32_t seconds = 0) {
  return "r=awardachievement&u=user&t=token&a=123&h=0&m=" + hash +
         "&v=" + v + (seconds ? "&o=" + std::to_string(seconds) : "");
}

void check_request_boundaries(Harness& h) {
  int checks = 0;
  for (auto seconds : {0U, 7U, std::numeric_limits<std::uint32_t>::max()}) {
    AwardRequestInput input{{"user", "token"}, {kAwardGameId, kAwardGameHash},
                            id, seconds};
    OwnedRequest request;
    CHECK(h, build_award_request(input, request) == ProtocolResult::Ok,
          "request boundary accepted");
    ++checks;
    CHECK(h, valid_award_post_data(request.post_data(), id, seconds),
          "built request validates");
    ++checks;
    OwnedRequest moved(std::move(request));
    CHECK(h, !request.valid() && moved.valid(), "request move transfers ownership");
    ++checks;
    CHECK(h, valid_award_post_data(moved.post_data(), id, seconds),
          "moved request validates");
    ++checks;
  }
  for (std::size_t n : {0U, 1U, 256U, 257U}) {
    std::string s(n, 'x');
    OwnedRequest out;
    CHECK(h, (n == 1 || n == 256) ==
                (build_award_request({{s, "token"},
                                      {kAwardGameId, kAwardGameHash}, id, 0},
                                     out) == ProtocolResult::Ok),
          "username boundary result");
    ++checks;
  }
  for (std::size_t n : {0U, 1U, 512U, 513U}) {
    std::string s(n, 'x');
    OwnedRequest out;
    CHECK(h, (n == 1 || n == 512) ==
                (build_award_request({{"user", s},
                                      {kAwardGameId, kAwardGameHash}, id, 0},
                                     out) == ProtocolResult::Ok),
          "token boundary result");
    ++checks;
  }
  std::string nul("x\0y", 3);
  for (bool username : {true, false}) {
    OwnedRequest out;
    CHECK(h, build_award_request(
                 {{username ? std::string_view(nul) : "user",
                   username ? "token" : std::string_view(nul)},
                  {kAwardGameId, kAwardGameHash}, id, 0},
                 out) == ProtocolResult::InvalidArgument,
          "request NUL rejected");
    ++checks;
  }
  for (auto game : {GameView{0, kAwardGameHash}, GameView{kAwardGameId, ""},
                    GameView{kAwardGameId, "0D02D0C796D09D6DF9109FFBA0DCA877"},
                    GameView{kAwardGameId, "bad"}}) {
    OwnedRequest out;
    CHECK(h, build_award_request({{"user", "token"}, game, id, 0}, out) ==
                ProtocolResult::InvalidArgument,
          "game boundary rejected");
    ++checks;
  }
  OwnedRequest out;
  CHECK(h, build_award_request({{"user", "token"},
                                {kAwardGameId, kAwardGameHash}, 0, 0},
                               out) == ProtocolResult::InvalidArgument,
        "zero achievement rejected");
  ++checks;
  h.group("request boundary group executed", checks, __LINE__);
}

void check_validator(Harness& h) {
  const std::string good = form();
  CHECK(h, valid_award_post_data(good, id, 0), "canonical form accepted");
  int checks = 1;
  const std::string prefix =
      "r=awardachievement&u=user&t=token&a=123&h=0&m=" + hash + "&v=" + v;
  for (const std::string& bad : {
           "u=user&t=token&a=123&h=0&m=" + hash + "&v=" + v,
           good + "&a=123", good + "&o=0", good + "&o=1&o=2",
           good + "&x=1", good + "&spectator=1", prefix + "&&",
           "r==awardachievement&" + prefix.substr(18),
           "r=awardachievement&u=&t=token&a=123&h=0&m=" + hash + "&v=" + v,
           "r=awardachievement&u=user&t=&a=123&h=0&m=" + hash + "&v=" + v,
           "r=wrong&u=user&t=token&a=123&h=0&m=" + hash + "&v=" + v,
           "r=awardachievement&u=user&t=token&a=124&h=0&m=" + hash + "&v=" + v,
           "r=awardachievement&u=user&t=token&a=123&h=1&m=" + hash + "&v=" + v,
           "r=awardachievement&u=user&t=token&a=123&h=0&m=bad&v=" + v,
           prefix + "0",
           "r=awardachievement&u=user&t=token&a=123&h=0&m=" + hash +
               "&v=0123456789ABCDEF0123456789abcdef",
           "r=awardachievement&u=user&t=token&a=123&h=0&m=" + hash +
               "&v=0123456789abcdef0123456789abcdeg"}) {
    CHECK(h, !valid_award_post_data(bad, id, 0),
          "malformed required-key form rejected");
    ++checks;
  }
  std::string nul = good;
  nul[2] = '\0';
  CHECK(h, !valid_award_post_data(nul, id, 0), "raw NUL rejected");
  ++checks;
  CHECK(h, !valid_award_post_data(std::string(4097, 'x'), id, 0),
        "4097-byte form rejected");
  ++checks;
  CHECK(h, valid_award_post_data(form(7), id, 7), "optional seconds accepted");
  ++checks;
  std::string wrong_o = form(7);
  wrong_o.replace(wrong_o.find("o=7"), 3, "o=8");
  CHECK(h, !valid_award_post_data(wrong_o, id, 7), "wrong seconds rejected");
  ++checks;
  CHECK(h, !valid_award_post_data(good, 0, 0), "zero expected id rejected");
  ++checks;
  h.group("validator group executed", checks, __LINE__);
}

void check_responses(Harness& h) {
  static_assert(static_cast<int>(AwardResult::InvalidResponse) == 4);
  AwardResponse out{AwardResult::Awarded, 99, 88, 77};
  const std::string success =
      R"({"Success":1,"Score":12,"SoftcoreScore":8,"AchievementID":123,"AchievementsRemaining":4})";
  CHECK(h, parse_award_response(id, 200, success, out) == AwardResult::Awarded,
        "success response awarded");
  int checks = 1;
  CHECK(h, out.new_player_score == 12 && out.new_player_score_softcore == 8 &&
              out.achievements_remaining == 4,
        "success fields copied");
  ++checks;
  const std::pair<const char*, AwardResult> cases[] = {
      {R"({"Success":1,"AchievementID":124})", AwardResult::InvalidResponse},
      {R"({"Success":1})", AwardResult::InvalidResponse},
      {R"({"Success":false,"Error":"User already has this achievement awarded."})",
       AwardResult::AlreadyAwarded},
      {R"({"Success":true,"Error":"User already has this achievement awarded.","AchievementID":123})",
       AwardResult::InvalidResponse},
      {R"({"Success":false,"Error":"User already has this achievement awarded.","AchievementID":123})",
       AwardResult::InvalidResponse},
      {R"({"Success":false,"Error":"Authentication failed"})",
       AwardResult::PermanentFailure},
      {R"({"Success":false,"Error":"Invalid achievement"})",
       AwardResult::PermanentFailure},
      {"{}", AwardResult::InvalidResponse}, {"{", AwardResult::InvalidResponse},
      {"", AwardResult::InvalidResponse},
      {R"({"Success":false,"Error":"bad"})", AwardResult::PermanentFailure}};
  for (const auto& test : cases) {
    CHECK(h, parse_award_response(id, 200, test.first, out) == test.second,
          "response class exact");
    ++checks;
  }
  std::string nul("{\"Success\":1,\0}", 15);
  CHECK(h, parse_award_response(id, 200, nul, out) == AwardResult::InvalidResponse,
        "response NUL rejected");
  ++checks;
  CHECK(h, parse_award_response(0, 200, success, out) == AwardResult::InvalidResponse,
        "zero response id rejected");
  ++checks;
  CHECK(h, parse_award_response(id, 200, std::string(65537, 'x'), out) ==
              AwardResult::InvalidResponse,
        "oversized response rejected");
  ++checks;
  for (int status : {408, 425, 429, 500, 599}) {
    CHECK(h, parse_award_response(id, status, "x", out) == AwardResult::Transient,
          "transient response status");
    ++checks;
  }
  for (int status : {400, 401, 404, 499, 600}) {
    CHECK(h, parse_award_response(id, status, "x", out) ==
                AwardResult::PermanentFailure,
          "permanent response status");
    ++checks;
  }
  CHECK(h, out.new_player_score == 0 && out.achievements_remaining == 0,
        "non-success fields cleared");
  ++checks;
  h.group("response group executed", checks, __LINE__);
}
}  // namespace

int main() {
  Harness h;
  check_request_boundaries(h);
  check_validator(h);
  check_responses(h);
  h.group("all test groups executed", h.groups, __LINE__);
  std::fprintf(stdout, "runtime CHECK evaluations: %d\n", h.checks);
  return h.failures == 0 ? 0 : 1;
}
