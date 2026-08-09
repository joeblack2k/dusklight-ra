#include "detectors.hpp"

#include <algorithm>

namespace dusk::ra::tp {

bool doing_anything_for_money(bool ordon_item, bool boomerang_owned) noexcept {
  return ordon_item && !boomerang_owned;
}

bool all_persistent_flags(const std::vector<bool>& flags) noexcept {
  return std::all_of(flags.begin(), flags.end(), [](bool flag) { return flag; });
}

void FinalMappingState::reset() noexcept {
  loaded_ = false;
  timed_active_ = false;
  timed_terminal_ = false;
  timed_blocked_ = false;
  timed_start_ms_ = 0;
  bridge_active_ = false;
  bridge_terminal_ = false;
  bridge_failed_ = false;
  bridge_blocked_ = false;
  ghost_keys_.reset();
  ghost_terminal_ = false;
}

std::vector<DetectionEvent> FinalMappingState::update(
    const FinalMappingFrame& frame) {
  std::vector<DetectionEvent> events;
  if (frame.loaded || !loaded_) {
    reset();
    loaded_ = true;
    for (auto key : frame.ghost_edges)
      if (key < ghost_keys_.size()) ghost_keys_.set(key);
    timed_terminal_ = frame.timed_rider_action == 41;
    bridge_terminal_ = frame.bridge_rider_action == 42;
    return events;
  }
  if (!frame.active) {
    reset();
    return events;
  }
  if (!frame.timed_scene) {
    timed_active_ = false;
    timed_blocked_ = false;
    timed_terminal_ = false;
  }
  if (!frame.bridge_scene) {
    bridge_active_ = false;
    bridge_failed_ = false;
    bridge_blocked_ = false;
    bridge_terminal_ = false;
  }
  for (auto key : frame.ghost_edges)
    if (key < ghost_keys_.size()) ghost_keys_.set(key);
  if (frame.ghosts_all && ghost_keys_.all() && !ghost_terminal_) {
    ghost_terminal_ = true;
    events.push_back(DetectionEvent::GhostRatsComplete);
  }

  const bool timed_arm = frame.timed_scene && frame.timed_rider &&
      frame.timed_rider_action == 13 &&
      frame.timed_leader_action == 10 && !frame.event_running &&
      frame.timed_leader_demo_mode == 0;
  if (timed_active_ && (!frame.timed_rider ||
      frame.monotonic_ms < timed_start_ms_ ||
      frame.monotonic_ms - timed_start_ms_ > 60000 ||
      (frame.timed_rider_action != 13 &&
       frame.timed_rider_action != 41))) {
    timed_active_ = false;
    timed_blocked_ = true;
  } else if (!timed_active_ && !timed_blocked_ && timed_arm) {
    timed_active_ = true;
    timed_start_ms_ = frame.monotonic_ms;
  } else if (timed_active_) {
    if (frame.timed_rider_action == 41 &&
               frame.timed_leader_lap >= 8 && !timed_terminal_) {
      timed_terminal_ = true;
      timed_active_ = false;
      events.push_back(DetectionEvent::TimedBulblinComplete);
    } else if (frame.timed_rider_action == 41) {
      timed_active_ = false;
      timed_blocked_ = true;
    }
  }
  timed_terminal_ = frame.timed_rider_action == 41;

  const bool bridge_arm = frame.bridge_scene && frame.bridge_rider &&
      frame.bridge_rider_action == 13 &&
      frame.bridge_leader_action == 15 &&
      !frame.event_running && frame.bridge_on_horse;
  if (bridge_active_ && (!frame.bridge_rider || !frame.bridge_on_horse)) {
    bridge_active_ = false;
    bridge_failed_ = true;
    bridge_blocked_ = true;
  } else if (!bridge_active_ && !bridge_blocked_ &&
             !bridge_terminal_ && bridge_arm) {
    bridge_active_ = true;
  } else if (bridge_active_) {
    if (frame.boar_force_get_off)
      bridge_failed_ = true;
    if (frame.bridge_rider_action == 42 && !bridge_terminal_) {
      bridge_terminal_ = true;
      if (!bridge_failed_ && frame.bridge_leader_lap == 2)
        events.push_back(DetectionEvent::BridgeDuelComplete);
      else
        bridge_blocked_ = true;
      bridge_active_ = false;
    }
  }
  bridge_terminal_ = frame.bridge_rider_action == 42;
  return events;
}

namespace {

bool add_distinct(std::vector<std::uint32_t>& ids, std::uint32_t id) {
  if (id == 0 || std::find(ids.begin(), ids.end(), id) != ids.end())
    return false;
  ids.push_back(id);
  return true;
}

}  // namespace

void MilestoneState::reset() noexcept {
  loaded_ = false;
  fire_seen_ = false;
  fortress_armed_ = false;
  fortress_key_ = 0;
  flight_armed_ = false;
  flight_rupees_ = 0;
  flight_chest_ = false;
  iza_offence_ = false;
  iza_demand_previous_ = false;
  iza_demand_active_ = false;
  iza_refused_ = false;
  iza_gameplay_after_demand_ = false;
}

std::vector<DetectionEvent> MilestoneState::update(
    const MilestoneFrame& frame) {
  std::vector<DetectionEvent> events;
  if (frame.loaded || !loaded_) {
    loaded_ = true;
    fire_seen_ = frame.fire_terminal;
    fortress_armed_ = frame.fortress_key_situation;
    fortress_key_ = frame.key_count;
    flight_armed_ = false;
    flight_rupees_ = 0;
    flight_chest_ = frame.flight_chest_edge;
    iza_offence_ = frame.iza_first_offence;
    iza_demand_previous_ = frame.iza_demand;
    iza_demand_active_ = false;
    iza_refused_ = false;
    iza_gameplay_after_demand_ = false;
    return events;
  }
  if (frame.fire_terminal && !fire_seen_) {
    events.push_back(DetectionEvent::FireAndFlameComplete);
    fire_seen_ = true;
  }
  fire_seen_ = frame.fire_terminal;

  if (!frame.fortress_scene) {
    fortress_armed_ = false;
  } else if (frame.fortress_key_situation && !fortress_armed_) {
    fortress_armed_ = true;
    fortress_key_ = frame.key_count;
  }
  if (frame.fortress_alert)
    fortress_armed_ = false;
  if (fortress_armed_ && frame.key_count > fortress_key_) {
    events.push_back(DetectionEvent::FortressKeyComplete);
    fortress_armed_ = false;
  }
  fortress_key_ = frame.key_count;

  if (!frame.flight_context) {
    flight_armed_ = false;
    flight_rupees_ = 0;
  } else if (frame.glide && !flight_armed_) {
    flight_armed_ = true;
    flight_rupees_ = 0;
    flight_chest_ = false;
  }
  if (!frame.glide && !flight_armed_)
    flight_rupees_ = 0;
  if (flight_armed_)
    flight_rupees_ += frame.qualifying_rupee_gets;
  if (flight_armed_ && frame.flight_chest_edge && !flight_chest_ &&
      flight_rupees_ >= 5) {
    events.push_back(DetectionEvent::FlightByFowlComplete);
    flight_armed_ = false;
  }
  flight_chest_ = frame.flight_chest_edge;

  if (frame.iza_first_offence)
    iza_offence_ = true;
  const bool demand_rise =
      frame.iza_demand && !iza_demand_previous_ && iza_offence_;
  if (demand_rise)
    iza_demand_active_ = true;
  if (iza_demand_active_ && frame.iza_demand && frame.iza_gameplay) {
    iza_refused_ = true;
    iza_gameplay_after_demand_ = true;
  }
  const bool payment_fall =
      !frame.iza_demand && iza_demand_previous_ && iza_demand_active_ &&
      iza_refused_;
  if (payment_fall) {
    events.push_back(DetectionEvent::IzaPaidComplete);
    iza_refused_ = false;
    iza_demand_active_ = false;
    iza_gameplay_after_demand_ = false;
  }
  iza_demand_previous_ = frame.iza_demand;
  return events;
}

void SpecialMappingState::reset() noexcept {
  loaded_ = false;
  horse_active_ = false;
  horse_failed_ = false;
  horse_rescued_ = false;
  halo_active_ = false;
  halo_shots_ = 0;
  halo_failed_ = false;
  puppies_ = 0;
  puppy_terminal_[0] = puppy_terminal_[1] = false;
  halo_complete_seen_ = false;
}

std::vector<DetectionEvent> SpecialMappingState::update(
    const SpecialFrame& frame) {
  std::vector<DetectionEvent> events;
  if (frame.loaded || !loaded_) {
    loaded_ = true;
    horse_active_ = false;
    horse_failed_ = false;
    horse_rescued_ = frame.epona_rescued;
    halo_active_ = false;
    halo_shots_ = 0;
    halo_failed_ = false;
    puppies_ = 0;
    puppy_terminal_[0] = puppy_terminal_[1] = false;
    halo_complete_seen_ = frame.bow_game_complete;
    if (frame.puppy_key >= 1 && frame.puppy_key <= 2)
      puppy_terminal_[frame.puppy_key - 1] = frame.puppy_food_complete;
    return events;
  }

  if (horse_active_ && frame.horse_throw_off)
    horse_failed_ = true;
  if (!frame.horse_run) {
    if (horse_failed_) {
      horse_active_ = false;
      horse_failed_ = false;
    }
  } else {
    if (!horse_active_ && !horse_rescued_ && !frame.epona_rescued)
      horse_active_ = true;
  }
  if (horse_active_ && !horse_failed_ && !horse_rescued_ &&
      frame.epona_rescued) {
    events.push_back(DetectionEvent::EponaTamed);
    horse_active_ = false;
  }
  horse_rescued_ = frame.epona_rescued;

  const bool halo_stage = frame.stage != nullptr &&
                          std::string_view(frame.stage) == "F_SP109";
  const bool halo_complete_rise =
      frame.bow_game_complete && !halo_complete_seen_;
  if (halo_stage && frame.bow_game_attempting && !halo_active_ &&
      !frame.bow_game_complete)
    halo_active_ = true;
  if (halo_active_) {
    halo_shots_ += frame.bow_arrow_shots;
    halo_failed_ |= frame.bow_target_hit || frame.hawkeye_used;
    if (halo_complete_rise && !halo_failed_ && halo_shots_ == 1)
      events.push_back(DetectionEvent::HaloComplete);
  }
  halo_complete_seen_ = frame.bow_game_complete;
  if (!halo_stage || (!frame.bow_game_attempting && !halo_complete_rise) ||
      halo_complete_rise || halo_shots_ > 1) {
    halo_active_ = false;
    halo_shots_ = 0;
    halo_failed_ = false;
  }

  if (frame.stage != nullptr && std::string_view(frame.stage) == "F_SP116" &&
      frame.puppy_key != 0 && frame.puppy_key <= 2) {
    const auto bit = static_cast<std::uint8_t>(1u << (frame.puppy_key - 1));
    const auto index = frame.puppy_key - 1;
    const bool fresh_terminal =
        frame.puppy_food_complete && !puppy_terminal_[index];
    puppy_terminal_[index] = frame.puppy_food_complete;
    if (fresh_terminal && (puppies_ & bit) == 0) {
      puppies_ = static_cast<std::uint8_t>(puppies_ | bit);
      if (puppies_ == 3)
        events.push_back(DetectionEvent::PuppyFetchComplete);
    }
  }
  return events;
}

bool created_player_bomb(void* retval) noexcept {
  return retval != nullptr &&
         *static_cast<fopAc_ac_c**>(retval) != nullptr;
}

bool genuine_puppet_death(std::int16_t action,
                          std::int16_t health) noexcept {
  return action == 5 && health == 0;
}

bool puppet_zelda_terminal(std::int16_t action, std::int16_t mode,
                           std::int16_t health) noexcept {
  return action == 5 && (mode == 10 || mode == 11) && health <= 0;
}

bool fortress_bulblin_terminal(std::int16_t action,
                               std::int16_t health) noexcept {
  return action == 21 && health <= 0;
}

bool aeralfos_terminal(std::uint8_t type, std::uint8_t action,
                       std::uint8_t subaction,
                       std::int16_t health) noexcept {
  return type == 0 && action == 1 && subaction == 4 && health <= 0;
}

void BossAttemptBank::reset() noexcept {
  attempts_ = {};
  loaded_ = false;
  last_edges_ = {};
  counts_ = {};
  last_dangoro_grab_ = false;
  last_iron_ball_throw_ = false;
}

void AdvancedBossAttemptBank::reset() noexcept {
  attempts_ = {};
  loaded_ = false;
  last_armogohma_disappear_ = false;
}

void ZantAttemptBank::reset() noexcept {
  loaded_ = false;
  present_ = false;
  active_ = false;
  failed_ = false;
  terminal_ = false;
  last_phase_ = 0;
  phase_mask_ = 0;
  mortal_draw_seen_ = false;
}

void ChallengeAttemptBank::reset() noexcept {
  loaded_ = false;
  trill_angry_ = false;
  trill_armed_ = false;
  goron_ids_.clear();
  coach_present_ = false;
  coach_route_active_ = false;
  coach_active_ = false;
  coach_failed_ = false;
  coach_terminal_ = false;
  skull_present_ = false;
  skull_active_ = false;
  puppet_active_ = false;
  puppet_ids_.clear();
  stone_active_ = false;
  stone_goal_ = false;
  stone_moves_ = 0;
  statue_states_.clear();
  timers_ = {};
}

void V019AttemptBank::reset() noexcept {
  loaded_ = false;
  castle_ = {};
  puppet_ = {};
  rider_ = {};
  fyrus_ = {};
  fortress_ = {};
  aeralfos_ = {};
}

std::vector<DetectionEvent> V019AttemptBank::update(
    const V019Frame& frame) {
  std::vector<DetectionEvent> events;
  const bool castle_terminal =
      frame.castle_bulblin && frame.castle_actor_set == 4 &&
      frame.castle_action == 47;
  const bool puppet_terminal =
      frame.puppet_zelda &&
      puppet_zelda_terminal(frame.puppet_action, frame.puppet_mode,
                            frame.puppet_health);
  const bool rider_phase =
      frame.dark_rider && frame.dark_rider_horse &&
      frame.dark_rider_action >= 1 && frame.dark_rider_action <= 5;
  const bool rider_terminal =
      frame.dark_rider && frame.dark_rider_action == 6;
  const bool fyrus_terminal = frame.fyrus && frame.fyrus_action == 12;
  const bool fortress_terminal =
      frame.fortress_bulblin && frame.fortress_actor_set == 0 &&
      fortress_bulblin_terminal(frame.fortress_action,
                                frame.fortress_health);
  const bool aeralfos_dead =
      frame.aeralfos &&
      aeralfos_terminal(frame.aeralfos_type, frame.aeralfos_action,
                        frame.aeralfos_subaction, frame.aeralfos_health);

  if (frame.loaded || !loaded_) {
    loaded_ = true;
    castle_ = {};
    puppet_ = {};
    rider_ = {};
    fyrus_ = {};
    fortress_ = {};
    aeralfos_ = {};
    castle_.present = frame.castle_bulblin;
    castle_.terminal = castle_terminal;
    puppet_.present = frame.puppet_zelda;
    puppet_.terminal = puppet_terminal;
    rider_.present = frame.dark_rider;
    rider_.phase = rider_phase;
    rider_.terminal = rider_terminal;
    rider_.paused = frame.paused;
    rider_.last_ms = frame.monotonic_ms;
    fyrus_.present = frame.fyrus;
    fyrus_.terminal = fyrus_terminal;
    fortress_.present = frame.fortress_bulblin;
    fortress_.terminal = fortress_terminal;
    aeralfos_.present = frame.aeralfos;
    aeralfos_.terminal = aeralfos_dead;
    return events;
  }

  if (!frame.castle_bulblin) {
    castle_ = {};
  } else {
    const bool just_armed = !castle_.present && !castle_terminal;
    if (just_armed)
      castle_.active = true;
    castle_.present = true;
    if (castle_.active &&
        (frame.castle_actor_set != 4 || frame.damage ||
         frame.magic_armor || !frame.iron_boots || frame.other_attack))
      castle_.failed = true;
    if (!just_armed && castle_.active && !castle_.failed &&
        castle_terminal && !castle_.terminal) {
      events.push_back(DetectionEvent::HyruleCastleBulblinBootsComplete);
      castle_.active = false;
    }
    castle_.terminal = castle_terminal;
  }

  if (!frame.puppet_zelda) {
    puppet_ = {};
  } else {
    const bool just_armed = !puppet_.present && !puppet_terminal;
    if (just_armed)
      puppet_.active = true;
    puppet_.present = true;
    if (puppet_.active && frame.puppet_bottle_timer != 0)
      puppet_.required_seen = true;
    if (puppet_.active &&
        (frame.damage || frame.magic_armor || frame.sword_cut ||
         frame.other_attack || frame.puppet_sword_timer != 0))
      puppet_.failed = true;
    if (!just_armed && puppet_.active && !puppet_.failed &&
        puppet_.required_seen && puppet_terminal && !puppet_.terminal) {
      events.push_back(DetectionEvent::PuppetZeldaBottleComplete);
      puppet_.active = false;
    }
    puppet_.terminal = puppet_terminal;
  }

  if (!frame.dark_rider) {
    rider_ = {};
  } else {
    const bool just_armed = !rider_.phase && rider_phase;
    if (just_armed) {
      rider_.active = true;
      rider_.elapsed_ms = 0;
      rider_.last_ms = frame.monotonic_ms;
      rider_.paused = frame.paused;
    } else if (rider_.active) {
      if (!rider_.paused && !frame.paused &&
          frame.monotonic_ms >= rider_.last_ms)
        rider_.elapsed_ms += frame.monotonic_ms - rider_.last_ms;
      rider_.last_ms = frame.monotonic_ms;
      rider_.paused = frame.paused;
      if (rider_.elapsed_ms > 60000 ||
          (!rider_phase && !rider_terminal))
        rider_.active = false;
      if (rider_.active && rider_terminal && !rider_.terminal) {
        events.push_back(DetectionEvent::DarkRiderTimedComplete);
        rider_.active = false;
      }
    }
    rider_.present = true;
    rider_.phase = rider_phase;
    rider_.terminal = rider_terminal;
  }

  if (!frame.fyrus) {
    fyrus_ = {};
  } else {
    const bool just_armed = !fyrus_.present && !fyrus_terminal;
    if (just_armed)
      fyrus_.active = true;
    fyrus_.present = true;
    if (fyrus_.active)
      fyrus_.count += frame.arrow_shots;
    if (fyrus_.active &&
        (frame.damage || frame.magic_armor || fyrus_.count > 3))
      fyrus_.failed = true;
    if (!just_armed && fyrus_.active && !fyrus_.failed &&
        fyrus_.count == 3 && fyrus_terminal && !fyrus_.terminal) {
      events.push_back(DetectionEvent::FyrusThreeArrowsComplete);
      fyrus_.active = false;
    }
    fyrus_.terminal = fyrus_terminal;
  }

  if (!frame.fortress_bulblin) {
    fortress_ = {};
  } else {
    const bool just_armed = !fortress_.present && !fortress_terminal;
    if (just_armed)
      fortress_.active = true;
    fortress_.present = true;
    if (fortress_.active &&
        (frame.fortress_actor_set != 0 || frame.damage ||
         frame.magic_armor))
      fortress_.failed = true;
    if (!just_armed && fortress_.active && !fortress_.failed &&
        fortress_terminal && !fortress_.terminal) {
      events.push_back(DetectionEvent::FortressBulblinCleanComplete);
      fortress_.active = false;
    }
    fortress_.terminal = fortress_terminal;
  }

  if (!frame.aeralfos) {
    aeralfos_ = {};
  } else {
    const bool just_armed = !aeralfos_.present && !aeralfos_dead;
    if (just_armed)
      aeralfos_.active = true;
    aeralfos_.present = true;
    if (aeralfos_.active &&
        (frame.aeralfos_type != 0 || frame.damage || frame.magic_armor))
      aeralfos_.failed = true;
    if (!just_armed && aeralfos_.active && !aeralfos_.failed &&
        aeralfos_dead && !aeralfos_.terminal) {
      events.push_back(DetectionEvent::AeralfosCleanComplete);
      aeralfos_.active = false;
    }
    aeralfos_.terminal = aeralfos_dead;
  }
  return events;
}

std::vector<DetectionEvent> ChallengeAttemptBank::update(
    const ChallengeFrame& frame) {
  std::vector<DetectionEvent> events;
  const bool skull_active =
      frame.skull_scene && frame.skull_present && frame.skull_stage == 4 &&
      !frame.skull_puppet_delete && frame.skull_action != 5;
  const bool skull_terminal =
      frame.skull_scene && frame.skull_present && frame.skull_stage == 4 &&
      frame.skull_action == 5;
  if (frame.loaded || !loaded_) {
    loaded_ = true;
    trill_angry_ = frame.trill_angry;
    trill_armed_ = false;
    goron_ids_.clear();
    coach_present_ = frame.coach_present;
    coach_route_active_ = frame.coach_route_active;
    coach_active_ = false;
    coach_failed_ = false;
    coach_terminal_ = frame.coach_terminal_switch;
    skull_present_ = frame.skull_present;
    skull_active_ = skull_active;
    puppet_active_ = false;
    puppet_ids_.clear();
    stone_active_ = false;
    stone_goal_ = frame.stone_goal;
    stone_moves_ = 0;
    statue_states_ = frame.statues;
    timers_ = {};
    return events;
  }

  if (!frame.trill_present) {
    trill_armed_ = false;
  } else {
    if (!trill_angry_ && frame.trill_angry && frame.trill_field_active)
      trill_armed_ = true;
    if (trill_armed_ && trill_angry_ && !frame.trill_angry &&
        !frame.trill_field_active && frame.trill_return_path) {
      events.push_back(DetectionEvent::TrillGuestDismissed);
      trill_armed_ = false;
    }
  }
  trill_angry_ = frame.trill_angry;

  if (!frame.goron_scene) {
    goron_ids_.clear();
  } else {
    for (const auto id : frame.goron_toss_ids) {
      if (add_distinct(goron_ids_, id) && goron_ids_.size() == 7)
        events.push_back(DetectionEvent::RollingGoronsComplete);
    }
  }

  if (!frame.coach_scene || !frame.coach_present) {
    coach_active_ = false;
    coach_failed_ = false;
    if (!frame.coach_scene)
      coach_route_active_ = false;
  } else {
    const bool just_armed =
        !coach_route_active_ && frame.coach_route_active &&
        !frame.coach_terminal_switch;
    if (just_armed) {
      coach_active_ = true;
      coach_failed_ = false;
    }
    if (coach_active_ &&
        (frame.coach_fire_count != 0 || frame.coach_damage != 0 ||
         frame.coach_switch_37 || frame.game_over))
      coach_failed_ = true;
    if (!just_armed && coach_active_ && !coach_failed_ &&
        frame.coach_terminal_switch && !coach_terminal_) {
      events.push_back(DetectionEvent::WagonCleanComplete);
      coach_active_ = false;
    }
  }
  coach_present_ = frame.coach_present;
  if (frame.coach_present)
    coach_route_active_ = frame.coach_route_active;
  coach_terminal_ = frame.coach_terminal_switch;

  if (!skull_active) {
    puppet_active_ = false;
    puppet_ids_.clear();
  } else {
    if (!skull_active_)
      puppet_active_ = true;
    if (puppet_active_) {
      for (const auto id : frame.puppet_death_ids) {
        if (add_distinct(puppet_ids_, id) && puppet_ids_.size() == 100) {
          events.push_back(DetectionEvent::PuppetHundredComplete);
          puppet_active_ = false;
        }
      }
    }
  }

  if (!frame.stone_scene || frame.statues.empty()) {
    stone_active_ = false;
    stone_moves_ = 0;
    statue_states_.clear();
  } else {
    bool recreated = statue_states_.size() != frame.statues.size();
    for (const auto& statue : frame.statues) {
      if (std::none_of(statue_states_.begin(), statue_states_.end(),
                       [&](const auto& old) { return old.id == statue.id; }))
        recreated = true;
    }
    if (recreated) {
      stone_active_ = false;
      stone_moves_ = 0;
      statue_states_ = frame.statues;
    }
    if (!stone_active_ && !frame.stone_goal)
      stone_active_ = true;
    if (stone_active_) {
      for (const auto& statue : frame.statues) {
        auto it = std::find_if(statue_states_.begin(), statue_states_.end(),
                               [&](const auto& old) {
                                 return old.id == statue.id;
                               });
        if (it == statue_states_.end())
          continue;
        const bool started = (it->state & 0x80) != 0;
        if (statue.state == 1 || statue.state == 2)
          it->state = static_cast<std::uint8_t>(statue.state | 0x80);
        else if (statue.state == 5 && started) {
          ++stone_moves_;
          it->state = 5;
        } else
          it->state = static_cast<std::uint8_t>(statue.state |
                                               (started ? 0x80 : 0));
      }
      if (!stone_goal_ && frame.stone_goal) {
        if (stone_moves_ == 12)
          events.push_back(DetectionEvent::StonePuzzleTwelveComplete);
        stone_active_ = false;
      }
    }
  }
  stone_goal_ = frame.stone_goal;

  for (std::size_t i = 0; i < timers_.size(); ++i) {
    auto& timer = timers_[i];
    const bool correct_run =
        skull_active && frame.skull_second_encounter == (i == 1);
    const bool just_armed = !skull_active_ && correct_run;
    if (just_armed) {
      timer.active = true;
      timer.terminal = false;
      timer.elapsed_ms = 0;
      timer.last_ms = frame.monotonic_ms;
      timer.paused = frame.paused;
    } else if (timer.active) {
      if (!frame.skull_scene || !frame.skull_present ||
          frame.skull_second_encounter != (i == 1)) {
        timer = {};
      } else {
        if (!timer.paused && !frame.paused &&
            frame.monotonic_ms >= timer.last_ms)
          timer.elapsed_ms += frame.monotonic_ms - timer.last_ms;
        timer.last_ms = frame.monotonic_ms;
        timer.paused = frame.paused;
        const std::uint64_t limit = i == 0 ? 220000 : 230000;
        if (timer.elapsed_ms > limit)
          timer.active = false;
        if (!just_armed && timer.active && skull_terminal &&
            !timer.terminal) {
          events.push_back(i == 0
                               ? DetectionEvent::SkullKidFirstTimedComplete
                               : DetectionEvent::SkullKidSecondTimedComplete);
          timer.active = false;
        }
        timer.terminal = skull_terminal;
      }
    }
  }
  skull_present_ = frame.skull_present;
  skull_active_ = skull_active;
  return events;
}

std::vector<DetectionEvent> ZantAttemptBank::update(
    const NativeSnapshot::ZantFrame& frame) {
  std::vector<DetectionEvent> events;
  const bool terminal = frame.present && frame.phase == 6 && frame.action == 22;
  if (frame.loaded || !loaded_) {
    loaded_ = true;
    present_ = frame.present;
    active_ = false;
    failed_ = false;
    terminal_ = terminal;
    last_phase_ = frame.phase;
    phase_mask_ = 0;
    mortal_draw_seen_ = false;
    return events;
  }
  if (!frame.present) {
    present_ = false;
    active_ = false;
    failed_ = true;
    terminal_ = false;
    return events;
  }
  const bool just_armed = !present_ && !failed_;
  if (just_armed && ((mortal_draw_only_ && frame.phase == 6) ||
                     (!mortal_draw_only_ && frame.phase == 1))) {
    active_ = true;
    phase_mask_ = mortal_draw_only_ ? (1u << 5) : 1u;
    last_phase_ = frame.phase;
  } else if (active_ && !failed_) {
    if (frame.damage || frame.magic_armor ||
        (mortal_draw_only_ &&
         (!terminal && (!frame.iron_boots ||
                        (frame.sword_cut && !frame.mortal_draw)))) ||
        (!mortal_draw_only_ &&
         (frame.phase < last_phase_ || frame.phase > last_phase_ + 1))) {
      failed_ = true;
    }
    if (!mortal_draw_only_ && frame.phase >= 1 && frame.phase <= 6) {
      phase_mask_ |= static_cast<std::uint8_t>(1u << (frame.phase - 1));
      last_phase_ = frame.phase;
    }
  }
  if (active_ && !failed_ && frame.mortal_draw)
    mortal_draw_seen_ = true;
  if (!just_armed && active_ && !failed_ && terminal && !terminal_) {
    if (!mortal_draw_only_ && phase_mask_ == 0x3f)
      events.push_back(DetectionEvent::ZantAllFormsComplete);
    if (mortal_draw_only_ && mortal_draw_seen_)
      events.push_back(DetectionEvent::ZantMortalDrawComplete);
    active_ = false;
  }
  present_ = true;
  terminal_ = terminal;
  return events;
}

std::vector<DetectionEvent> AdvancedBossAttemptBank::update(
    const NativeSnapshot::AdvancedBossFrame& frame) {
  std::vector<DetectionEvent> events;
  const bool present[5] = {frame.stallord, frame.darkhammer,
                           frame.darknut_temple, frame.armogohma,
                           frame.phantom_zant};
  const bool terminal[5] = {
      frame.stallord && frame.stallord_dead &&
          frame.stallord_phase == 2 && frame.stallord_arg0 == 2 &&
          frame.stallord_action == 5,
      frame.darkhammer && frame.darkhammer_action == 25,
      frame.darknut_temple && frame.darknut_type == 0 &&
          frame.darknut_action_mode1 == 0xE,
      frame.armogohma && frame.armogohma_disappear &&
          !last_armogohma_disappear_,
      frame.phantom_zant && frame.phantom_zant_action == 5,
  };
  const bool restricted[5] = {
      frame.stallord &&
          (frame.damage || frame.magic_armor ||
           (frame.stallord_phase == 2 && frame.sword_cut)),
      frame.darkhammer &&
          (frame.damage || frame.magic_armor || frame.clawshot_launch),
      frame.darknut_temple &&
          (frame.darknut_type != 0 || frame.damage || frame.magic_armor ||
           (frame.darknut_action_mode1 != 0xE && !frame.iron_boots)),
      frame.armogohma &&
          (frame.damage || frame.magic_armor || frame.sword_cut),
      frame.phantom_zant &&
          (frame.damage || frame.magic_armor ||
           (frame.sword_cut && !frame.mortal_draw)),
  };
  if (frame.loaded || !loaded_) {
    loaded_ = true;
    for (std::size_t i = 0; i < attempts_.size(); ++i) {
      attempts_[i].present = present[i];
      attempts_[i].active = false;
      attempts_[i].failed = false;
      attempts_[i].terminal = terminal[i];
      attempts_[i].mortal_draw_seen = false;
    }
    last_armogohma_disappear_ = frame.armogohma_disappear;
    return events;
  }
  for (std::size_t i = 0; i < attempts_.size(); ++i) {
    auto& attempt = attempts_[i];
    if (!present[i]) {
      attempt = {};
      continue;
    }
    const bool just_armed = !attempt.present && !attempt.failed;
    if (just_armed)
      attempt.active = true;
    attempt.present = true;
    if (i == 4 && frame.mortal_draw)
      attempt.mortal_draw_seen = true;
    if (attempt.active && !attempt.failed && restricted[i])
      attempt.failed = true;
    if (!just_armed && attempt.active && !attempt.failed && terminal[i] &&
        !attempt.terminal && (i != 4 || attempt.mortal_draw_seen)) {
      static constexpr DetectionEvent completions[5] = {
          DetectionEvent::StallordCleanComplete,
          DetectionEvent::DarkhammerCleanComplete,
          DetectionEvent::TempleOfTimeDarknutComplete,
          DetectionEvent::ArmogohmaCleanComplete,
          DetectionEvent::PhantomZantCleanComplete};
      events.push_back(completions[i]);
      attempt.active = false;
    }
    attempt.terminal = terminal[i];
  }
  last_armogohma_disappear_ = frame.armogohma_disappear;
  return events;
}

std::vector<DetectionEvent> BossAttemptBank::update(
    const NativeSnapshot::BossFrame& frame) {
  std::vector<DetectionEvent> events;
  const bool present[10] = {
      frame.diababa, frame.fyrus, frame.morpheel, frame.argorok,
      frame.beast_ganon, frame.ook, frame.dangoro, frame.deku_toad,
      frame.death_sword, frame.blizzeta};
  const bool terminal[10] = {
      frame.diababa && frame.action == 4,
      frame.fyrus && frame.action == 12,
      frame.morpheel && frame.anim_id == 0x14,
      frame.argorok && frame.argorok_dead,
      frame.beast_ganon && frame.beast_ganon_dead,
      frame.ook && frame.ook_action == 30,
      frame.dangoro && frame.dangoro_action == 10,
      frame.deku_toad && frame.deku_dead != 0,
      frame.death_sword && frame.death_sword_action == 20,
      frame.blizzeta && frame.blizzeta_action == 9};
  bool restricted[10] = {
      frame.diababa && frame.action == 2 &&
          ((frame.mode == 1 && frame.anim_frame >= 54.0f) || frame.mode >= 2),
      frame.fyrus && !terminal[1] && !frame.heavy_boots,
      false,
      frame.argorok && (frame.damage || frame.magic_armor),
      frame.beast_ganon && (frame.now_wolf || frame.wolf),
      frame.ook && (frame.damage || counts_[5] > 2),
      frame.dangoro && (frame.damage || counts_[6] > 3),
      frame.deku_toad && (frame.damage || frame.player_bomb),
      frame.death_sword &&
          (frame.damage || frame.magic_armor || frame.clawshot_launch ||
           counts_[8] > 3),
      frame.blizzeta &&
          (frame.damage || frame.magic_armor || counts_[9] > 13)};
  const unsigned edge_values[10] = {
      0, 0, 0, 0, 0, static_cast<unsigned>(frame.boomerang_id),
      0, 0, frame.arrow_shots, 0};
  if (frame.loaded || !loaded_) {
    loaded_ = true;
    for (std::size_t i = 0; i < attempts_.size(); ++i) {
      attempts_[i].present = present[i];
      attempts_[i].terminal = terminal[i];
      attempts_[i].active = false;
      attempts_[i].failed = false;
      last_edges_[i] = static_cast<std::int32_t>(edge_values[i]);
      counts_[i] = 0;
    }
    last_dangoro_grab_ = frame.dangoro_action == 8;
    last_iron_ball_throw_ = frame.iron_ball_throws != 0;
    return events;
  }
  for (std::size_t i = 0; i < attempts_.size(); ++i) {
    auto& attempt = attempts_[i];
    if (!present[i]) {
      attempt = {};
      counts_[i] = 0;
      last_edges_[i] = 0;
      continue;
    }
    const bool just_armed = !attempt.present && !attempt.failed;
    if (just_armed)
      attempt.active = true;
    attempt.present = true;
    if (!just_armed && attempt.active) {
      if (i == 5 && frame.boomerang_id != 0 &&
          frame.boomerang_id != last_edges_[i])
        ++counts_[i];
      if (i == 6 && frame.dangoro_action == 8 && !last_dangoro_grab_)
        ++counts_[i];
      if (i == 8)
        counts_[i] += frame.arrow_shots;
      if (i == 9 && frame.iron_ball_throws != 0 &&
          !last_iron_ball_throw_)
        ++counts_[i];
    }
    last_edges_[i] = static_cast<std::int32_t>(edge_values[i]);
    restricted[5] = frame.ook && (frame.damage || counts_[5] > 2);
    restricted[6] = frame.dangoro && (frame.damage || counts_[6] > 3);
    restricted[8] = frame.death_sword &&
                    (frame.damage || frame.magic_armor ||
                     frame.clawshot_launch || counts_[8] > 3);
    restricted[9] = frame.blizzeta &&
                    (frame.damage || frame.magic_armor || counts_[9] > 13);
    if (attempt.active && !attempt.failed && (frame.damage || restricted[i]))
      attempt.failed = true;
    if (!just_armed && attempt.active && !attempt.failed && terminal[i] &&
        !attempt.terminal) {
      static constexpr DetectionEvent kCompletions[10] = {
          DetectionEvent::DiababaComplete, DetectionEvent::FyrusComplete,
          DetectionEvent::MorpheelComplete, DetectionEvent::ArgorokComplete,
          DetectionEvent::BeastGanonComplete, DetectionEvent::OokComplete,
          DetectionEvent::DangoroComplete, DetectionEvent::DekuToadComplete,
          DetectionEvent::DeathSwordComplete, DetectionEvent::BlizzetaComplete};
      events.push_back(kCompletions[i]);
      attempt.active = false;
    }
    attempt.terminal = terminal[i];
  }
  last_dangoro_grab_ = frame.dangoro_action == 8;
  last_iron_ball_throw_ = frame.iron_ball_throws != 0;
  return events;
}

void TpMilestoneState::reset() noexcept {
  trill_attack_ = false;
  trill_attack_armed_ = false;
  trill_peace_paid_ = false;
  pumpkin_actor_ = nullptr;
  pumpkin_zero_ = false;
}

std::vector<DetectionEvent> LostPostState::update(
    const LostPostObservation& observation) noexcept {
  if (observation.loaded) {
    completed_ = 0;
    return {};
  }
  const std::uint8_t newly_completed =
      observation.completed & static_cast<std::uint8_t>(~completed_);
  completed_ |= observation.completed;
  if (completed_ == 0x3f && newly_completed != 0)
    return {DetectionEvent::LostPostComplete};
  return {};
}

void LostPostState::reset() noexcept {
  completed_ = 0;
}

std::vector<DetectionEvent> TpMilestoneState::update_trill(
    const TrillTransaction& transaction) {
  std::vector<DetectionEvent> events;
  if (transaction.payment_diff >= 20 && transaction.price_diff == 0)
    events.push_back(DetectionEvent::TrillNestegg);
  if (transaction.payment_diff == 1 && transaction.price_diff > 0)
    events.push_back(DetectionEvent::TrillOneRupee);
  return events;
}

std::vector<DetectionEvent> TpMilestoneState::update_trill_attack(
    bool actor_present, bool attack, int payment_diff, bool loaded) {
  std::vector<DetectionEvent> events;
  if (loaded || !actor_present) {
    trill_attack_ = actor_present && attack;
    trill_attack_armed_ = false;
    trill_peace_paid_ = false;
    return events;
  }
  if (attack && !trill_attack_) {
    trill_attack_ = true;
    trill_attack_armed_ = true;
    trill_peace_paid_ = false;
  } else if (attack) {
    trill_attack_armed_ = true;
  }
  if (trill_attack_armed_ && payment_diff == 1)
    trill_peace_paid_ = true;
  if (trill_attack_ && !attack) {
    if (trill_attack_armed_ && trill_peace_paid_)
      events.push_back(DetectionEvent::TrillPeace);
    trill_attack_ = false;
    trill_attack_armed_ = false;
    trill_peace_paid_ = false;
  }
  return events;
}

std::vector<DetectionEvent> TpMilestoneState::update_pumpkin(
    const PumpkinObservation& observation) {
  std::vector<DetectionEvent> events;
  if (observation.loaded || observation.actor == nullptr ||
      observation.actor != pumpkin_actor_) {
    pumpkin_actor_ = observation.actor;
    pumpkin_zero_ = false;
    if (observation.loaded)
      return events;
  }
  if (observation.actor == nullptr || observation.type != 0)
    return events;
  if (pumpkin_zero_ && observation.scale > 0.0f)
    events.push_back(DetectionEvent::PumpkinRegrown);
  pumpkin_zero_ = observation.scale == 0.0f;
  return events;
}

void DetectorBank::reset() noexcept {
  gameplay_ = false;
  finish_ = false;
  armogohma_eye_smash_ = false;
  fishing_state_ = false;
  paused_ = false;
  fishing_distraction_ = false;
  fishing_ms_ = 0;
  last_monotonic_ms_ = 0;
  monotonic_seen_ = false;
  duel_ = false;
  attempt_active_ = false;
  attempt_failed_ = false;
  life_ = 0;
  balloon_score_ = 0;
  goat_herding_complete_ = false;
  canoe_riding_ = false;
  fishing_catch_ = FishingCatch::None;
  fish_catch_flow_ = false;
  fish_kind_ = FishingKind::None;
  fish_hena_ = false;
  fish_record_ = false;
  fish_release_selected_ = false;
  lure_heart_ = false;
  puppy_carrying_ = false;
  cucco_playing_ = false;
  barnes_water_armed_ = false;
  golden_cucco_message_ = false;
  hena_ejection_ = false;
  loach_pending_release_ = false;
  tp_sp128_active_ = false;
  tp_sp128_failed_ = false;
  tp_sp128_switch_ = false;
  tp_morpheel_present_ = false;
  tp_morpheel_switch_ = false;
  tp_raca_present_ = false;
  tp_raca_bit_ = false;
  tp_sumo_active_ = false;
  tp_sumo_failed_ = false;
  tp_sumo_bo_ = false;
  tp_bridge_active_ = false;
  tp_bridge_failed_ = false;
  tp_bridge_terminal_ = false;
  boot_catch_count_ = 0;
}

DetectionFrame DetectorBank::update(const NativeSnapshot& snapshot) {
  DetectionFrame frame;
  if (!snapshot.gameplay) {
    reset();
    return frame;
  }

  frame.persistent_states = snapshot.persistent_states;
  if (snapshot.slingshot_owned)
    frame.persistent_states.set(
        static_cast<std::size_t>(PersistentState::Slingshot));
  if (snapshot.bottle_count == 4)
    frame.persistent_states.set(
        static_cast<std::size_t>(PersistentState::AllBottles));
  const bool load = snapshot.save_loaded || !gameplay_;
  if (load) {
    gameplay_ = true;
    finish_ = snapshot.ganondorf_finish;
    armogohma_eye_smash_ = snapshot.armogohma_eye_smash;
    fishing_state_ = snapshot.ganondorf_fishing_distraction;
    paused_ = snapshot.paused;
    fishing_distraction_ = false;
    fishing_ms_ = 0;
    last_monotonic_ms_ = snapshot.monotonic_ms;
    monotonic_seen_ = true;
    duel_ = snapshot.ganondorf_duel;
    attempt_active_ = false;
    attempt_failed_ = false;
    life_ = snapshot.life;
    balloon_score_ = snapshot.balloon_score;
    goat_herding_complete_ =
        snapshot.goat_herding && snapshot.meter_max == 20 &&
        snapshot.meter_count == snapshot.meter_max;
    canoe_riding_ = snapshot.canoe_riding;
    fishing_catch_ = snapshot.fishing_catch;
    fish_catch_flow_ = snapshot.fish_catch_flow;
    fish_kind_ = snapshot.fish_kind;
    fish_hena_ = snapshot.hena_present;
    fish_record_ = snapshot.fish_record;
    fish_release_selected_ = snapshot.fish_release_selected;
    lure_heart_ = snapshot.lure_heart;
    puppy_carrying_ = snapshot.puppy_carrying;
    cucco_playing_ = snapshot.cucco_playing;
    barnes_water_armed_ = false;
    golden_cucco_message_ = snapshot.golden_cucco_message;
    hena_ejection_ = snapshot.hena_ejection;
    tp_sp128_active_ = false;
    tp_sp128_failed_ = false;
    tp_sp128_switch_ = snapshot.tp_sp128_switch_e0;
    tp_morpheel_present_ = snapshot.tp_morpheel_present;
    tp_morpheel_switch_ = snapshot.tp_morpheel_switch;
    tp_raca_present_ = snapshot.tp_raca_present;
    tp_raca_bit_ = snapshot.tp_raca_bit72;
    tp_sumo_active_ = false;
    tp_sumo_failed_ = false;
    tp_sumo_bo_ = false;
    tp_bridge_active_ = false;
    tp_bridge_failed_ = false;
    tp_bridge_terminal_ = snapshot.tp_bridge_terminal;
    frame.save_loaded = true;
    return frame;
  }

  if (!snapshot.tp_sp128) {
    tp_sp128_active_ = false;
    tp_sp128_failed_ = false;
  } else {
    if (!tp_sp128_active_ && snapshot.tp_sp128_enemy_count != 0 &&
        !snapshot.tp_sp128_switch_e0)
      tp_sp128_active_ = true;
    if (tp_sp128_active_ && snapshot.tp_sp128_enemy_failed)
      tp_sp128_failed_ = true;
    if (tp_sp128_active_ && !tp_sp128_failed_ && snapshot.tp_sp128_switch_e0 &&
        !tp_sp128_switch_)
      frame.events.push_back(DetectionEvent::PrettyGoodComplete);
    tp_sp128_switch_ = snapshot.tp_sp128_switch_e0;
  }
  if (!snapshot.tp_morpheel_present) {
    tp_morpheel_present_ = false;
    tp_morpheel_switch_ = false;
  } else {
    if (snapshot.tp_morpheel_active && snapshot.tp_morpheel_action_zero &&
        !tp_morpheel_switch_ && snapshot.tp_morpheel_switch)
      frame.events.push_back(DetectionEvent::MorpheelSwitchComplete);
    tp_morpheel_present_ = true;
    tp_morpheel_switch_ = snapshot.tp_morpheel_switch;
  }
  if (!snapshot.tp_raca_present) {
    tp_raca_present_ = false;
    tp_raca_bit_ = false;
  } else {
    if (tp_raca_present_ && snapshot.tp_raca_type_zero && !tp_raca_bit_ &&
        snapshot.tp_raca_bit72)
      frame.events.push_back(DetectionEvent::CuccosComplete);
    tp_raca_present_ = true;
    tp_raca_bit_ = snapshot.tp_raca_bit72;
  }

  const bool sumo_proc = snapshot.tp_sumo_present &&
      snapshot.tp_sumo_win;
  if (!snapshot.tp_sumo_present) {
    tp_sumo_active_ = false;
    tp_sumo_failed_ = false;
  } else {
    bool just_armed = false;
    if (!tp_sumo_active_ && snapshot.tp_sumo_second && !sumo_proc) {
      tp_sumo_active_ = true;
      tp_sumo_bo_ = snapshot.tp_sumo_bo;
      just_armed = true;
    }
    if (tp_sumo_active_ && snapshot.tp_sumo_grab)
      tp_sumo_failed_ = true;
    if (!just_armed && tp_sumo_active_ && !tp_sumo_failed_ && sumo_proc) {
      frame.events.push_back(tp_sumo_bo_
          ? DetectionEvent::SumoBoComplete
          : DetectionEvent::SumoGoronComplete);
      tp_sumo_active_ = false;
    }
  }

  if (!snapshot.tp_bridge_present) {
    tp_bridge_active_ = false;
    tp_bridge_failed_ = false;
  } else {
    bool just_armed = false;
    if (!tp_bridge_active_ && !snapshot.tp_bridge_terminal)
      tp_bridge_active_ = true;
    if (tp_bridge_active_ && !tp_bridge_terminal_ &&
        !snapshot.tp_bridge_terminal)
      just_armed = true;
    if (tp_bridge_active_ && snapshot.tp_bridge_north)
      tp_bridge_failed_ = true;
    if (!just_armed && tp_bridge_active_ && !tp_bridge_failed_ &&
        snapshot.tp_bridge_terminal && !tp_bridge_terminal_)
      frame.events.push_back(DetectionEvent::BridgeBulblinComplete);
    tp_bridge_terminal_ = snapshot.tp_bridge_terminal;
  }

  if (balloon_score_ < kBalloonScoreTarget &&
      snapshot.balloon_score >= kBalloonScoreTarget) {
    frame.events.push_back(DetectionEvent::BalloonScoreReached);
  }

  const bool goat_herding_complete =
      snapshot.goat_herding && snapshot.meter_max == 20 &&
      snapshot.meter_count == snapshot.meter_max;
  if (!goat_herding_complete_ && goat_herding_complete &&
      snapshot.goat_time_ms > 0 &&
      snapshot.goat_time_ms <= kGoatHerdingTimeTargetMs) {
    frame.events.push_back(DetectionEvent::GoatHerdingUnderOneMinute);
  }

  if (canoe_riding_ && !snapshot.canoe_riding &&
      snapshot.meter_count >= kRapidRideScoreTarget) {
    frame.events.push_back(DetectionEvent::RapidRideScoreReached);
  }

  if (fishing_catch_ == FishingCatch::None &&
      snapshot.fishing_catch != FishingCatch::None) {
    switch (snapshot.fishing_catch) {
      case FishingCatch::Skullfish:
        frame.events.push_back(DetectionEvent::SkullfishCaught);
        break;
      case FishingCatch::Bombfish:
        frame.events.push_back(DetectionEvent::BombfishCaught);
        break;
      case FishingCatch::RupeeBag:
        frame.events.push_back(DetectionEvent::RupeeBagCaught);
        break;
      case FishingCatch::EmptyCan:
        frame.events.push_back(DetectionEvent::EmptyCanCaught);
        break;
      case FishingCatch::Twig:
        frame.events.push_back(DetectionEvent::TwigCaught);
        break;
      case FishingCatch::Wheel:
        frame.events.push_back(DetectionEvent::WheelCaught);
        break;
      case FishingCatch::Boot:
        break;
      case FishingCatch::None:
        break;
    }
  }

  const bool fish_catch_edge = !fish_catch_flow_ && snapshot.fish_catch_flow;
  if (fish_catch_edge && snapshot.hena_present && snapshot.fish_record) {
    switch (snapshot.fish_kind) {
      case FishingKind::Bass:
        frame.events.push_back(DetectionEvent::RecordBassCaught);
        break;
      case FishingKind::Loach:
        frame.events.push_back(DetectionEvent::RecordLoachCaught);
        break;
      case FishingKind::Pike:
        frame.events.push_back(DetectionEvent::RecordPikeCaught);
        break;
      case FishingKind::Catfish:
        frame.events.push_back(DetectionEvent::RecordCatfishCaught);
        break;
      default:
        break;
    }
  }
  if (fish_catch_edge && snapshot.hena_present &&
      snapshot.fish_kind == FishingKind::Loach)
    loach_pending_release_ = true;
  if (loach_pending_release_ && snapshot.fish_release_selected &&
      !fish_release_selected_ && snapshot.hena_present) {
    frame.events.push_back(DetectionEvent::LoachReleased);
    loach_pending_release_ = false;
  }
  if (!lure_heart_ && snapshot.lure_heart && snapshot.hena_present)
    frame.events.push_back(DetectionEvent::LureHeartCaught);
  if (!puppy_carrying_ && snapshot.puppy_carrying)
    frame.events.push_back(DetectionEvent::PuppyCarried);
  if (!cucco_playing_ && snapshot.cucco_playing)
    frame.events.push_back(DetectionEvent::CuccoControlled);
  if (snapshot.barnes_water == BarnesWaterState::Active) {
    barnes_water_armed_ = true;
  } else if (snapshot.barnes_water == BarnesWaterState::Complete &&
             barnes_water_armed_) {
    frame.events.push_back(DetectionEvent::BarnesWaterDrop);
    barnes_water_armed_ = false;
  } else if (snapshot.barnes_water == BarnesWaterState::Absent) {
    barnes_water_armed_ = false;
  }
  if (!golden_cucco_message_ && snapshot.golden_cucco_message)
    frame.events.push_back(DetectionEvent::GoldenCuccoMessage);
  if (!hena_ejection_ && snapshot.hena_ejection)
    frame.events.push_back(DetectionEvent::HenaEjection);
  if (fish_catch_edge && snapshot.fishing_catch == FishingCatch::Boot &&
      snapshot.fish_kind == FishingKind::None) {
    ++boot_catch_count_;
    if (boot_catch_count_ == 2)
      frame.events.push_back(DetectionEvent::SecondBootCaught);
  }

  const bool finish_edge = !finish_ && snapshot.ganondorf_finish;
  if (finish_edge)
    frame.events.push_back(DetectionEvent::GanondorfFinished);
  if (!armogohma_eye_smash_ && snapshot.armogohma_eye_smash)
    frame.events.push_back(DetectionEvent::ArmogohmaEyeSmash);
  if (snapshot.ganondorf_fishing_distraction && !snapshot.paused &&
      fishing_state_ && !paused_ && monotonic_seen_ &&
      snapshot.monotonic_ms >= last_monotonic_ms_) {
    fishing_ms_ += snapshot.monotonic_ms - last_monotonic_ms_;
    if (!fishing_distraction_ && fishing_ms_ >= 3000) {
      frame.events.push_back(DetectionEvent::GanondorfFishingDistraction);
      fishing_distraction_ = true;
    }
  } else if (!snapshot.ganondorf_fishing_distraction) {
    fishing_ms_ = 0;
    fishing_distraction_ = false;
  }
  last_monotonic_ms_ = snapshot.monotonic_ms;
  if (finish_edge && snapshot.max_life == 15 && !snapshot.magic_armor_owned &&
      snapshot.bottle_count <= 1)
    frame.events.push_back(DetectionEvent::HeartOfGold);
  if (finish_edge && snapshot.magic_armor_equipped && snapshot.rupees == 0)
    frame.events.push_back(DetectionEvent::PowerOfGold);

  if (!duel_ && snapshot.ganondorf_duel) {
    attempt_active_ = true;
    attempt_failed_ = false;
    frame.events.push_back(DetectionEvent::GanondorfDuelBegin);
  }

  if (attempt_active_ && !attempt_failed_ &&
      ((duel_ && snapshot.life < life_) || snapshot.magic_armor_equipped)) {
    attempt_failed_ = true;
    attempt_active_ = false;
    frame.events.push_back(DetectionEvent::GanondorfDuelFail);
  }

  if (finish_edge && attempt_active_) {
    attempt_active_ = false;
    frame.events.push_back(DetectionEvent::GanondorfDuelComplete);
  } else if (duel_ && !snapshot.ganondorf_duel && attempt_active_) {
    attempt_active_ = false;
    attempt_failed_ = true;
    frame.events.push_back(DetectionEvent::GanondorfDuelFail);
  }

  gameplay_ = true;
  finish_ = snapshot.ganondorf_finish;
  armogohma_eye_smash_ = snapshot.armogohma_eye_smash;
  fishing_state_ = snapshot.ganondorf_fishing_distraction;
  paused_ = snapshot.paused;
  last_monotonic_ms_ = snapshot.monotonic_ms;
  monotonic_seen_ = true;
  duel_ = snapshot.ganondorf_duel;
  life_ = snapshot.life;
  balloon_score_ = snapshot.balloon_score;
  goat_herding_complete_ = goat_herding_complete;
  canoe_riding_ = snapshot.canoe_riding;
  fishing_catch_ = snapshot.fishing_catch;
  fish_catch_flow_ = snapshot.fish_catch_flow;
  fish_kind_ = snapshot.fish_kind;
  fish_hena_ = snapshot.hena_present;
  fish_record_ = snapshot.fish_record;
  fish_release_selected_ = snapshot.fish_release_selected;
  lure_heart_ = snapshot.lure_heart;
  puppy_carrying_ = snapshot.puppy_carrying;
  cucco_playing_ = snapshot.cucco_playing;
  golden_cucco_message_ = snapshot.golden_cucco_message;
  hena_ejection_ = snapshot.hena_ejection;
  frame.ganondorf_attempt_active =
      attempt_active_ || snapshot.ganondorf_finish;
  return frame;
}

}  // namespace dusk::ra::tp
