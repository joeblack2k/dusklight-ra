#include "protocol/award_protocol.hpp"

#include <iostream>
#include <string>

using namespace dusk::ra::core::protocol;
int main() {
  AwardRequestInput input{{"user", "token"}, {kAwardGameId, kAwardGameHash}, 123, 7};
  OwnedRequest request;
  if (build_award_request(input, request) != ProtocolResult::Ok ||
      request.post_data().size() > kMaxAwardRequestBytes ||
      !valid_award_post_data(request.post_data(), 123, 7))
    return 1;
  const auto form = request.post_data();
  if (form.find("r=awardachievement") == std::string_view::npos ||
      form.find("h=0") == std::string_view::npos || form.find("o=7") == std::string_view::npos)
    return 1;
  AwardResponse response;
  if (parse_award_response(123, 503, "x", response) != AwardResult::Transient ||
      parse_award_response(123, 400, "x", response) != AwardResult::PermanentFailure)
    return 1;
  const std::string success =
      R"({"Success":1,"Score":12,"SoftcoreScore":8,"AchievementID":123,"AchievementsRemaining":4})";
  if (parse_award_response(123, 200, success, response) != AwardResult::Awarded) return 2;
  if (response.new_player_score != 12 || response.new_player_score_softcore != 8 ||
      response.achievements_remaining != 4) return 3;
  if (parse_award_response(124, 200, success, response) != AwardResult::InvalidResponse) return 4;
  if (parse_award_response(123, 200, R"({"Success":1,"AchievementID":123})", response) != AwardResult::Awarded) return 5;
  if (parse_award_response(123, 200, R"({"Success":false,"Error":"User already has this achievement awarded."})",
                           response) != AwardResult::AlreadyAwarded) return 6;
  if (parse_award_response(123, 200, "{}", response) != AwardResult::InvalidResponse) return 7;
  if (parse_award_response(123, 200, "{", response) != AwardResult::InvalidResponse) return 8;
  if (valid_award_post_data("r=awardachievement&u=x&t=y&a=123&h=1&m=" +
                                std::string(kAwardGameHash) + "&v=0123456789abcdef0123456789abcdef",
                            123, 0))
    return 1;
  return 0;
}
