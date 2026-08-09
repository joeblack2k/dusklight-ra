#include "provider_core.hpp"
#include "detectors.hpp"

#include <array>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <set>
#include <tuple>
#include <vector>

using namespace dusk::ra::tp;

#include "validation_traces.inc"

static_assert(area_flag_tbox_id(0x0020) == 29);
static_assert(area_flag_tbox_id(0x0708) == 35);

static void check(bool value, const char* what) {
  if (!value) {
    std::cerr << what << "\n";
    std::exit(1);
  }
}

static std::set<std::string> opened_validation_traces;

static std::ifstream open_trace(const char* path) {
  std::ifstream input(path);
  if (input.is_open())
    opened_validation_traces.emplace(path);
  return input;
}

static void check_validation_traces() {
  const std::set<std::string> expected(
      kExpectedValidationTraces.begin(), kExpectedValidationTraces.end());
  const std::set<std::string> actual = opened_validation_traces;
  for (const auto expected : kExpectedValidationTraces)
    if (!actual.count(std::string(expected)))
      std::cerr << expected << "\n";
  for (const auto& path : actual)
    if (!expected.count(path))
      std::cerr << path << "\n";
  check(actual == expected,
        "validation trace set mismatch");
}

static bool parse_uint64(std::string_view text, std::uint64_t& value) {
  const auto result =
      std::from_chars(text.data(), text.data() + text.size(), value, 10);
  return result.ec == std::errc{} &&
         result.ptr == text.data() + text.size();
}

static bool parse_bool(std::string_view text, bool& value) {
  std::uint64_t parsed = 0;
  if (!parse_uint64(text, parsed) || parsed > 1)
    return false;
  value = parsed != 0;
  return true;
}

static Snapshot snap(std::string state = {}, std::string attempt = {},
                     std::string evidence = "ok", std::uint64_t generation = 0,
                     bool save_loaded = false) {
  return {generation, std::move(state), std::move(attempt), std::move(evidence), save_loaded};
}

static Event event(std::uint64_t sequence, EventKind kind, std::string value = {},
                   std::uint64_t generation = 0) {
  return {sequence, generation, kind, std::move(value)};
}

static bool same(const std::array<std::uint8_t, 32>& first,
                 const std::array<std::uint8_t, 32>& second) {
  return first == second;
}

struct TraceResult {
  DetectionFrame last;
  std::vector<DetectionFrame> frames;
  std::vector<DetectionEvent> events;
};

static TraceResult replay(const char* path) {
  auto input = open_trace(path);
  check(input.good(), path);
  DetectorBank detector;
  TraceResult result;
  std::string line;
  while (std::getline(input, line)) {
    if (line.empty() || line[0] == '#')
      continue;
    std::istringstream row(line);
    unsigned gameplay, loaded, slingshot, bottles, duel, finish, life, armor;
    std::uint32_t score;
    std::uint64_t persistent_low = 0;
    std::uint64_t persistent_high = 0;
    unsigned goat_herding = 0;
    unsigned goat_count = 0;
    unsigned goat_total = 0;
    std::uint32_t goat_time_ms = 0;
    unsigned canoe_riding = 0;
    unsigned fishing_catch = 0;
    unsigned hena = 0;
    unsigned fish_flow = 0;
    unsigned fish_kind = 0;
    unsigned fish_record = 0;
    unsigned fish_release = 0;
    unsigned lure_heart = 0;
    unsigned puppy_carrying = 0;
    unsigned cucco_playing = 0;
    unsigned barnes_water = 0;
    unsigned grotto_pots = 0;
    unsigned hena_flags = 0;
    unsigned golden_cucco_message = 0;
    unsigned hena_ejection = 0;
    unsigned armogohma_hits = 0, armogohma_smash = 0, fishing_distraction = 0,
             paused = 0;
    std::uint64_t monotonic_ms = 0;
    unsigned max_life = 0, armor_owned = 0, rupees = 0;
    check(static_cast<bool>(row >> gameplay >> loaded >> slingshot >> bottles >>
                            score >> duel >> finish >> life >> armor),
          "trace row");
    row >> persistent_low >> persistent_high;
    row >> goat_herding >> goat_count >> goat_total >> goat_time_ms >>
        canoe_riding >> fishing_catch;
    row >> hena >> fish_flow >> fish_kind >> fish_record >> fish_release >>
        lure_heart >> puppy_carrying >> cucco_playing;
    unsigned fixture_padding = 0;
    row >> barnes_water >> grotto_pots >> hena_flags >>
        golden_cucco_message >> hena_ejection;
    row >> armogohma_hits >> armogohma_smash >> fishing_distraction >> paused >>
        monotonic_ms >> max_life >> armor_owned >> rupees;
    PersistentStates persistent(persistent_low);
    if (grotto_pots != 0)
      persistent.set(static_cast<std::size_t>(PersistentState::GrottoPots));
    if (hena_flags == 0x7fff)
      persistent.set(
          static_cast<std::size_t>(PersistentState::HenaFishingFlags));
    for (std::size_t bit = 0; bit < 64; ++bit) {
      if ((persistent_high & (std::uint64_t{1} << bit)) != 0)
        persistent.set(bit + 64);
    }
    result.last = detector.update(
        {gameplay != 0, loaded != 0, slingshot != 0,
         static_cast<std::uint8_t>(bottles), score, duel != 0, finish != 0,
         static_cast<std::uint8_t>(armogohma_hits), armogohma_smash != 0,
         fishing_distraction != 0, paused != 0, monotonic_ms,
         static_cast<std::uint16_t>(life),
         static_cast<std::uint16_t>(max_life), armor_owned != 0,
         armor != 0, static_cast<std::uint16_t>(rupees),
         persistent,
         goat_herding != 0, static_cast<std::uint8_t>(goat_count),
         static_cast<std::uint8_t>(goat_total), goat_time_ms,
         canoe_riding != 0, static_cast<FishingCatch>(fishing_catch),
         hena != 0, fish_flow != 0, static_cast<FishingKind>(fish_kind),
         fish_record != 0, fish_release != 0, lure_heart != 0,
         puppy_carrying != 0, cucco_playing != 0,
         static_cast<BarnesWaterState>(barnes_water),
         golden_cucco_message != 0, hena_ejection != 0});
    result.frames.push_back(result.last);
    result.events.insert(result.events.end(), result.last.events.begin(),
                         result.last.events.end());
  }
  return result;
}

static std::vector<DetectionEvent> replay_milestone(const char* path) {
  auto input = open_trace(path);
  check(input.good(), path);
  TpMilestoneState state;
  std::vector<DetectionEvent> events;
  std::string line;
  while (std::getline(input, line)) {
    if (line.empty() || line[0] == '#')
      continue;
    std::istringstream row(line);
    char operation = '\0';
    row >> operation;
    std::vector<DetectionEvent> frame;
    if (operation == 'T') {
      TrillTransaction transaction;
      check(static_cast<bool>(
                row >> transaction.payment_diff >> transaction.price_diff),
            "Trill trace row");
      frame = state.update_trill(transaction);
    } else if (operation == 'A') {
      unsigned present = 0;
      unsigned attack = 0;
      int payment_diff = 0;
      unsigned loaded = 0;
      check(static_cast<bool>(
                row >> present >> attack >> payment_diff >> loaded),
            "Trill attack trace row");
      frame = state.update_trill_attack(
          present != 0, attack != 0, payment_diff, loaded != 0);
    } else if (operation == 'P') {
      std::uintptr_t actor_id = 0;
      PumpkinObservation observation;
      unsigned loaded = 0;
      check(static_cast<bool>(
                row >> actor_id >> observation.type >> observation.scale >>
                loaded),
            "pumpkin trace row");
      observation.actor =
          actor_id == 0 ? nullptr : reinterpret_cast<const void*>(actor_id);
      observation.loaded = loaded != 0;
      frame = state.update_pumpkin(observation);
    } else {
      check(false, "unknown milestone trace operation");
    }
    row >> std::ws;
    check(row.eof(), "milestone trace trailing data");
    events.insert(events.end(), frame.begin(), frame.end());
  }
  return events;
}

static void check_events(const TraceResult& result,
                         std::initializer_list<DetectionEvent> expected,
                         const char* what) {
  check(result.events == std::vector<DetectionEvent>(expected), what);
}

static std::vector<DetectionEvent> replay_batch_fixture(const char* path,
                                                        unsigned id) {
  auto input = open_trace(path);
  check(input.good(), path);
  std::vector<DetectionEvent> events;
  std::string line;
  DetectorBank bank;
  LostPostState lost;
  MilestoneState milestone;
  SpecialMappingState special;
  FinalMappingState final;
  while (std::getline(input, line)) {
    if (line.empty() || line[0] == '#')
      continue;
    std::set<std::string> seen;
    std::map<std::string, std::string> values;
    std::istringstream row(line);
    std::string token;
    while (row >> token) {
      const auto equals = token.find('=');
      check(equals != std::string::npos && equals != 0 && equals + 1 < token.size(),
            "typed trace key=value");
      const auto key = token.substr(0, equals);
      check(seen.insert(key).second, "typed trace duplicate key");
      values.emplace(key, token.substr(equals + 1));
    }
    auto get = [&](const char* key) {
      const auto it = values.find(key);
      return it == values.end() ? std::string("0") : it->second;
    };
    auto number = [&](const char* key) {
      const auto value = get(key);
      std::uint64_t parsed = 0;
      check(parse_uint64(value, parsed) &&
                parsed <= std::numeric_limits<unsigned>::max(),
            "typed trace number");
      return static_cast<unsigned>(parsed);
    };
    auto boolean = [&](const char* key) {
      bool parsed = false;
      check(parse_bool(get(key), parsed), "typed trace boolean");
      return parsed;
    };
    auto bounded = [&](const char* key, std::uint64_t maximum) {
      std::uint64_t parsed = 0;
      check(parse_uint64(get(key), parsed) && parsed <= maximum,
            "typed trace bounded number");
      return parsed;
    };
    auto tboxes = [&](const char* key, std::initializer_list<unsigned> expected) {
      std::vector<unsigned> ids;
      std::istringstream csv(get(key));
      std::string item;
      while (std::getline(csv, item, ',')) {
        check(!item.empty(), "typed tbox empty ID");
        std::size_t used = 0;
        const auto id = std::stoul(item, &used, 0);
        check(used == item.size() && id <= 255, "typed tbox ID");
        check(std::find(ids.begin(), ids.end(), id) == ids.end(),
              "typed tbox duplicate ID");
        ids.push_back(static_cast<unsigned>(id));
      }
      std::vector<bool> flags;
      for (const auto id : ids)
        check(std::find(expected.begin(), expected.end(), id) != expected.end(),
              "typed tbox unknown ID");
      for (const auto wanted : expected)
        flags.push_back(std::find(ids.begin(), ids.end(), wanted) != ids.end());
      return all_persistent_flags(flags);
    };
    const std::set<std::string> common{
        "gameplay", "loaded", "switch", "present", "active", "action_zero",
        "stage", "room", "layer", "enemy_count", "enemy_failed",
        "state", "boomerang", "tbox", "post0", "post1", "post2", "post3",
        "post4", "post5", "type", "flow", "fire_terminal",
        "fortress_key_situation", "fortress_scene", "key_count",
        "fortress_alert", "glide", "flight_context", "qualifying_rupee",
        "flight_chest_edge", "iza_first_offence", "iza_demand",
        "iza_gameplay", "horse_run", "epona_rescued", "horse_throw_off",
        "bow_game_attempting", "hawkeye_used", "bow_arrow_shots",
        "bow_target_hit", "bow_game_complete", "puppy_food_complete",
        "puppy_key", "ghosts_all", "ghost_edges", "timed_scene",
        "bridge_scene", "timed_rider", "timed_rider_action",
        "timed_leader_action", "timed_leader_demo_mode", "timed_leader_lap",
        "bridge_rider", "bridge_rider_action", "bridge_leader_action",
        "bridge_leader_lap", "bridge_on_horse", "event_running",
        "boar_force_get_off", "monotonic_ms", "ordon_0516", "ordon_0519",
        "ordon_0520", "ordon_0524", "ordon_0530", "ordon_0533",
        "sumo_present", "sumo_bo", "sumo_second", "sumo_grab", "sumo_win",
        "bridge_present", "bridge_north", "bridge_terminal", "raca_present",
        "raca_type_zero", "raca_bit72"};
    for (const auto& [key, value] : values)
      check(common.count(key) != 0, "typed trace unknown key");
    if (id == 417742 || id == 419978 || id == 419982 || id == 420002) {
      MilestoneFrame frame;
      frame.loaded = boolean("loaded");
      frame.fire_terminal = boolean("fire_terminal");
      frame.fortress_key_situation = boolean("fortress_key_situation");
      frame.fortress_scene = boolean("fortress_scene");
      frame.key_count = number("key_count");
      frame.fortress_alert = boolean("fortress_alert");
      frame.glide = boolean("glide");
      frame.flight_context = boolean("flight_context");
      frame.qualifying_rupee_gets = number("qualifying_rupee");
      frame.flight_chest_edge = boolean("flight_chest_edge");
      frame.iza_first_offence = boolean("iza_first_offence");
      frame.iza_demand = boolean("iza_demand");
      frame.iza_gameplay = boolean("iza_gameplay");
      const auto frame_events = milestone.update(frame);
      events.insert(events.end(), frame_events.begin(), frame_events.end());
      continue;
    }
    if (id == 419994) {
      const auto aggregate = all_persistent_flags(
          {boolean("ordon_0516"), boolean("ordon_0519"),
           boolean("ordon_0520"), boolean("ordon_0524"),
           boolean("ordon_0530"), boolean("ordon_0533")});
      check(aggregate == (path == std::string(
                                     "tests/fixtures/tp-provider/419994-positive.trace")),
            "Ordon aggregate fixture");
      continue;
    }
    if (id == 420681 || id == 420683 || id == 420685 || id == 422650) {
      NativeSnapshot snapshot;
      snapshot.gameplay = boolean("gameplay");
      snapshot.save_loaded = boolean("loaded");
      snapshot.tp_sumo_present = boolean("sumo_present");
      snapshot.tp_sumo_bo = boolean("sumo_bo");
      snapshot.tp_sumo_second = boolean("sumo_second");
      snapshot.tp_sumo_grab = boolean("sumo_grab");
      snapshot.tp_sumo_win = boolean("sumo_win");
      snapshot.tp_bridge_present = boolean("bridge_present");
      snapshot.tp_bridge_north = boolean("bridge_north");
      snapshot.tp_bridge_terminal = boolean("bridge_terminal");
      snapshot.tp_raca_present = boolean("raca_present");
      snapshot.tp_raca_type_zero = boolean("raca_type_zero");
      snapshot.tp_raca_bit72 = boolean("raca_bit72");
      auto frame = bank.update(snapshot);
      events.insert(events.end(), frame.events.begin(), frame.events.end());
      continue;
    }
    if (id == 419977 || id == 419979 || id == 419997) {
      SpecialFrame frame;
      frame.loaded = boolean("loaded");
      frame.horse_run = boolean("horse_run");
      frame.epona_rescued = boolean("epona_rescued");
      frame.horse_throw_off = boolean("horse_throw_off");
      const auto stage = get("stage");
      frame.stage = stage.c_str();
      frame.bow_game_attempting = boolean("bow_game_attempting");
      frame.hawkeye_used = boolean("hawkeye_used");
      frame.bow_arrow_shots = number("bow_arrow_shots");
      frame.bow_target_hit = boolean("bow_target_hit");
      frame.bow_game_complete = boolean("bow_game_complete");
      frame.puppy_food_complete = boolean("puppy_food_complete");
      frame.puppy_key = number("puppy_key");
      const auto frame_events = special.update(frame);
      events.insert(events.end(), frame_events.begin(), frame_events.end());
      continue;
    }
    if (id == 398931 || id == 420679 || id == 420680) {
      FinalMappingFrame frame;
      frame.loaded = boolean("loaded");
      frame.active = boolean("active");
      frame.ghosts_all = boolean("ghosts_all");
      if (values.count("ghost_edges")) {
        std::istringstream edges(get("ghost_edges"));
        std::string item;
        while (std::getline(edges, item, ',')) {
          check(!item.empty(), "typed ghost edge");
          unsigned edge = 0;
          const auto parsed = std::from_chars(item.data(), item.data() + item.size(),
                                              edge, 10);
          check(parsed.ec == std::errc{} &&
                    parsed.ptr == item.data() + item.size() && edge < 22,
                "typed ghost edge range");
          frame.ghost_edges.push_back(static_cast<std::uint8_t>(edge));
        }
      }
      frame.timed_scene = boolean("timed_scene");
      frame.bridge_scene = boolean("bridge_scene");
      frame.timed_rider = boolean("timed_rider");
      frame.timed_rider_action = static_cast<std::int16_t>(
          bounded("timed_rider_action", std::numeric_limits<std::int16_t>::max()));
      frame.timed_leader_action = static_cast<std::int16_t>(
          bounded("timed_leader_action", std::numeric_limits<std::int16_t>::max()));
      frame.timed_leader_demo_mode = static_cast<std::int8_t>(
          bounded("timed_leader_demo_mode", std::numeric_limits<std::int8_t>::max()));
      frame.timed_leader_lap = static_cast<std::int8_t>(
          bounded("timed_leader_lap", std::numeric_limits<std::int8_t>::max()));
      frame.bridge_rider = boolean("bridge_rider");
      frame.bridge_rider_action = static_cast<std::int16_t>(
          bounded("bridge_rider_action", std::numeric_limits<std::int16_t>::max()));
      frame.bridge_leader_action = static_cast<std::int16_t>(
          bounded("bridge_leader_action", std::numeric_limits<std::int16_t>::max()));
      frame.bridge_leader_lap = static_cast<std::int8_t>(
          bounded("bridge_leader_lap", std::numeric_limits<std::int8_t>::max()));
      frame.bridge_on_horse = boolean("bridge_on_horse");
      frame.event_running = boolean("event_running");
      frame.boar_force_get_off = boolean("boar_force_get_off");
      frame.monotonic_ms = bounded("monotonic_ms",
                                   std::numeric_limits<std::uint64_t>::max());
      const auto frame_events = final.update(frame);
      events.insert(events.end(), frame_events.begin(), frame_events.end());
      continue;
    }
    if (id == 417540) {
      unsigned completed = 0;
      static constexpr std::array<std::tuple<const char*, unsigned, unsigned>,
                                  6>
          keys{{{"R_SP116", 5, 1106}, {"R_SP109", 2, 58},
                {"F_SP00", 0, 45}, {"D_SB01", 49, 57},
                {"F_SP113", 0, 25}, {"F_SP112", 1, 0}}};
      if (values.count("type") == 0 || number("type") == 2)
        for (unsigned i = 0; i < keys.size(); ++i)
          if (get("stage") == std::get<0>(keys[i]) &&
              number("room") == std::get<1>(keys[i]) &&
              number("flow") == std::get<2>(keys[i]))
            completed = 1u << i;
      auto frame = lost.update({static_cast<std::uint8_t>(completed),
                                boolean("loaded")});
      events.insert(events.end(), frame.begin(), frame.end());
      continue;
    }
    NativeSnapshot snapshot;
    snapshot.gameplay = boolean("gameplay");
    snapshot.save_loaded = boolean("loaded");
    snapshot.tp_morpheel_present = id == 411907 && boolean("present");
    snapshot.tp_morpheel_active = id == 411907 && boolean("active");
    snapshot.tp_morpheel_action_zero = id == 411907 && boolean("action_zero");
    snapshot.tp_morpheel_switch = id == 411907 && boolean("switch");
    snapshot.tp_sp128 = id == 417407 && get("stage") == "F_SP128" &&
                        number("room") == 0 && number("layer") == 0;
    snapshot.tp_sp128_enemy_count = number("enemy_count");
    snapshot.tp_sp128_enemy_failed = boolean("enemy_failed");
    snapshot.tp_sp128_switch_e0 = boolean("switch");
    if (id == 398929)
      snapshot.persistent_states.set(static_cast<std::size_t>(
          PersistentState::DoingAnythingForMoney),
          doing_anything_for_money(number("state") == 1, boolean("boomerang")));
    if (id == 413343)
      snapshot.persistent_states.set(static_cast<std::size_t>(
          PersistentState::VillageSecrets), number("state") == 10);
    if (id == 413344)
      snapshot.persistent_states.set(static_cast<std::size_t>(
          PersistentState::TempleOfTreasures),
          tboxes("tbox", {45, 46, 47, 48}));
    if (id == 415258)
      snapshot.persistent_states.set(static_cast<std::size_t>(
          PersistentState::HyliaTreasure),
          tboxes("tbox", {29, 28, 27, 12, 10, 8, 7, 6, 5, 4, 3, 2, 1, 0}));
    if (id == 398929 || id == 413343 || id == 413344 || id == 415258)
      check(has_persistent_state(
                snapshot.persistent_states,
                id == 398929 ? PersistentState::DoingAnythingForMoney
                : id == 413343 ? PersistentState::VillageSecrets
                : id == 413344 ? PersistentState::TempleOfTreasures
                               : PersistentState::HyliaTreasure) ==
                (id == 398929 ? (number("state") == 1 && !boolean("boomerang"))
                 : id == 413343 ? number("state") == 10
                 : id == 413344 ? tboxes("tbox", {45, 46, 47, 48})
                 : tboxes("tbox", {29, 28, 27, 12, 10, 8, 7, 6, 5, 4, 3, 2, 1, 0})),
            "persistent typed helper");
    const auto frame = bank.update(snapshot);
    events.insert(events.end(), frame.events.begin(), frame.events.end());
  }
  return events;
}

static void final_mapping_tests() {
  FinalMappingState state;
  FinalMappingFrame load{};
  load.loaded = true;
  load.active = true;
  check(state.update(load).empty(), "Ordon is persistent-owned");
  load.loaded = false;
  check(state.update(load).empty(), "Ordon duplicate load");

  state.reset();
  FinalMappingFrame ghosts{};
  ghosts.active = true;
  ghosts.timed_scene = true;
  ghosts.bridge_scene = true;
  ghosts.ghosts_all = true;
  for (unsigned i = 0; i < 22; ++i)
    ghosts.ghost_edges.push_back(static_cast<std::uint8_t>(i));
  FinalMappingFrame initial{};
  initial.active = true;
  initial.timed_scene = true;
  initial.bridge_scene = true;
  check(state.update(initial).empty(), "ghost initial frame");
  check(state.update(ghosts).size() == 1, "ghost exact placement set");
  check(state.update(ghosts).empty(), "ghost duplicate set");
  load.loaded = true;
  state.update(load);
  load.loaded = false;
  ghosts.ghost_edges.clear();
  for (unsigned i = 0; i < 21; ++i)
    ghosts.ghost_edges.push_back(static_cast<std::uint8_t>(i));
  check(state.update(ghosts).empty(), "ghost incomplete after reset");
  ghosts.ghost_edges.push_back(21);
  check(state.update(ghosts).size() == 1, "ghost complete after reset");
  check(state.update(ghosts).empty(), "ghost load reset");

  state.reset();
  FinalMappingFrame timed{};
  timed.active = true;
  timed.timed_scene = true;
  state.update(timed);
  timed.timed_rider = true;
  timed.timed_rider_action = 13;
  timed.timed_leader_action = 10;
  timed.monotonic_ms = 100;
  check(state.update(timed).empty(), "timed arm");
  timed.timed_leader_lap = 8;
  timed.timed_rider_action = 41;
  timed.monotonic_ms = 60100;
  check(state.update(timed).size() == 1, "timed exact 60000ms");
  state.reset();
  state.update(initial);
  timed.timed_rider_action = 13;
  timed.monotonic_ms = 100;
  state.update(timed);
  timed.timed_rider_action = 41;
  timed.monotonic_ms = 70101;
  check(state.update(timed).empty(), "timed timeout latch");
  timed.timed_rider_action = 13;
  timed.monotonic_ms = 70200;
  state.update(timed);
  timed.timed_rider_action = 41;
  check(state.update(timed).empty(), "timed no rearm");
  timed.timed_scene = false;
  state.update(timed);
  timed.timed_scene = true;
  timed.timed_rider_action = 13;
  timed.monotonic_ms = 80000;
  state.update(timed);
  timed.timed_rider_action = 41;
  timed.monotonic_ms = 80001;
  check(state.update(timed).size() == 1, "timed scene rearm");
  state.reset();
  timed.timed_rider_action = 13;
  timed.monotonic_ms = 100;
  state.update(initial);
  check(state.update(timed).empty(), "timed rearm");
  timed.timed_leader_lap = 8;
  timed.timed_rider_action = 41;
  timed.monotonic_ms = 200;
  check(state.update(timed).size() == 1, "timed terminal");
  state.reset();
  state.update(initial);
  timed.timed_rider_action = 13;
  timed.timed_leader_lap = 0;
  timed.monotonic_ms = 100;
  state.update(timed);
  timed.timed_rider_action = 41;
  timed.monotonic_ms = 200;
  check(state.update(timed).empty(), "timed lap negative");
  state.reset();
  state.update(initial);
  timed.timed_rider_action = 13;
  timed.timed_leader_lap = 8;
  state.update(timed);
  timed.timed_rider = false;
  check(state.update(timed).empty(), "timed actor loss");
  timed.timed_rider = true;
  timed.timed_rider_action = 13;
  timed.monotonic_ms = 300;
  check(state.update(timed).empty(), "timed actor reappears");
  timed.timed_rider_action = 41;
  timed.monotonic_ms = 301;
  check(state.update(timed).empty(), "timed actor loss blocks terminal");

  state.reset();
  FinalMappingFrame bridge{};
  bridge.active = true;
  bridge.bridge_scene = true;
  state.update(bridge);
  bridge.bridge_rider = true;
  bridge.bridge_rider_action = 13;
  bridge.bridge_leader_action = 15;
  bridge.bridge_on_horse = true;
  check(state.update(bridge).empty(), "bridge arm");
  bridge.bridge_rider_action = 42;
  bridge.bridge_leader_lap = 2;
  check(state.update(bridge).size() == 1, "bridge terminal");
  state.reset();
  state.update(initial);
  bridge.bridge_rider_action = 13;
  bridge.bridge_leader_lap = 2;
  state.update(bridge);
  bridge.bridge_rider_action = 42;
  bridge.boar_force_get_off = true;
  check(state.update(bridge).empty(), "bridge forced get-off");
  state.reset();
  state.update(initial);
  bridge.boar_force_get_off = false;
  bridge.bridge_rider_action = 13;
  bridge.bridge_leader_lap = 1;
  state.update(bridge);
  bridge.bridge_rider_action = 42;
  check(state.update(bridge).empty(), "bridge lap negative");
  state.reset();
  FinalMappingFrame bridge_loss{};
  bridge_loss.active = true;
  bridge_loss.bridge_scene = true;
  state.update(bridge_loss);
  bridge_loss.bridge_rider = true;
  bridge_loss.bridge_rider_action = 13;
  bridge_loss.bridge_leader_action = 15;
  bridge_loss.bridge_on_horse = true;
  state.update(bridge_loss);
  bridge_loss.bridge_rider = false;
  check(state.update(bridge_loss).empty(), "bridge actor loss");
  bridge_loss.bridge_rider = true;
  bridge_loss.bridge_rider_action = 13;
  bridge_loss.bridge_leader_lap = 2;
  check(state.update(bridge_loss).empty(), "bridge actor reappears");
  bridge_loss.bridge_rider_action = 42;
  check(state.update(bridge_loss).empty(), "bridge actor loss blocks terminal");
  bridge_loss.bridge_scene = false;
  bridge_loss.bridge_rider = false;
  bridge_loss.bridge_rider_action = 0;
  state.update(bridge_loss);
  bridge_loss.bridge_scene = true;
  bridge_loss.bridge_rider_action = 13;
  bridge_loss.bridge_leader_action = 15;
  bridge_loss.bridge_on_horse = true;
  state.update(bridge_loss);
  bridge_loss.bridge_rider_action = 42;
  check(state.update(bridge_loss).empty(), "bridge scene rearm requires fresh arm");
}

static std::vector<DetectionEvent> replay_boss(const char* path) {
  auto input = open_trace(path);
  check(input.good(), path);
  BossAttemptBank bank;
  std::vector<DetectionEvent> events;
  std::size_t rows = 0;
  std::string line;
  while (std::getline(input, line)) {
    if (line.empty() || line[0] == '#')
      continue;
    ++rows;
    std::istringstream row(line);
    char operation = '\0';
    NativeSnapshot::BossFrame frame{};
    check(static_cast<bool>(row >> operation), "boss trace operation");
    if (operation == 'B') {
      unsigned loaded, diababa, fyrus, heavy_boots, morpheel, argorok,
          argorok_dead, magic_armor, beast_ganon, beast_ganon_dead, now_wolf,
          wolf, damage;
      check(static_cast<bool>(
                row >> loaded >> diababa >> frame.action >> frame.mode >>
                frame.anim_frame >> fyrus >> heavy_boots >> morpheel >>
                frame.anim_id >> argorok >> argorok_dead >> magic_armor >>
                beast_ganon >> beast_ganon_dead >> now_wolf >> wolf >>
                damage),
            "legacy boss trace row");
      frame.loaded = loaded != 0;
      frame.diababa = diababa != 0;
      frame.fyrus = fyrus != 0;
      frame.heavy_boots = heavy_boots != 0;
      frame.morpheel = morpheel != 0;
      frame.argorok = argorok != 0;
      frame.argorok_dead = argorok_dead != 0;
      frame.magic_armor = magic_armor != 0;
      frame.beast_ganon = beast_ganon != 0;
      frame.beast_ganon_dead = beast_ganon_dead != 0;
      frame.now_wolf = now_wolf != 0;
      frame.wolf = wolf != 0;
      frame.damage = damage != 0;
    } else {
      unsigned loaded, damage, magic_armor, ook, dangoro, deku_toad, deku_dead,
          death_sword, blizzeta, clawshot_launch, player_bomb;
      check(static_cast<bool>(
                row >> loaded >> damage >> magic_armor >> ook >>
                frame.ook_action >> frame.boomerang_id >> dangoro >>
                frame.dangoro_action >> deku_toad >> deku_dead >>
                death_sword >> frame.death_sword_action >> blizzeta >>
                frame.blizzeta_action >> clawshot_launch >> player_bomb >>
                frame.iron_ball_throws >> frame.arrow_shots),
            "native boss trace row");
      row >> std::ws;
      check(row.peek() == std::char_traits<char>::eof(),
            "native boss trace trailing data");
      check(operation == 'N', "boss trace operation");
      frame.loaded = loaded != 0;
      frame.damage = damage != 0;
      frame.magic_armor = magic_armor != 0;
      frame.ook = ook != 0;
      frame.dangoro = dangoro != 0;
      frame.deku_toad = deku_toad != 0;
      frame.deku_dead = static_cast<std::uint8_t>(deku_dead);
      frame.death_sword = death_sword != 0;
      frame.blizzeta = blizzeta != 0;
      frame.clawshot_launch = clawshot_launch != 0;
      frame.player_bomb = player_bomb != 0;
    }
    auto frame_events = bank.update(frame);
    events.insert(events.end(), frame_events.begin(), frame_events.end());
  }
  check(rows != 0, "boss trace has no data rows");
  return events;
}

static std::vector<DetectionEvent> replay_advanced_boss(const char* path) {
  auto input = open_trace(path);
  check(input.good(), path);
  AdvancedBossAttemptBank bank;
  std::vector<DetectionEvent> events;
  std::string line;
  while (std::getline(input, line)) {
    if (line.empty() || line[0] == '#')
      continue;
    std::istringstream row(line);
    char op;
    NativeSnapshot::AdvancedBossFrame frame{};
    unsigned loaded, stallord, arg0, phase, dead, darkhammer, darknut, type,
        armogohma, disappear, phantom, damage, armor, clawshot, sword, mortal,
        boots;
    check(static_cast<bool>(
              row >> op >> loaded >> stallord >> arg0 >> frame.stallord_action >>
              phase >> dead >> darkhammer >> frame.darkhammer_action >>
              darknut >> frame.darknut_action_mode1 >> type >> armogohma >>
              disappear >> phantom >> frame.phantom_zant_action >> damage >>
              armor >> clawshot >> sword >> mortal >> boots),
          "advanced boss trace row");
    row >> std::ws;
    check(row.eof(), "advanced boss trace trailing data");
    check(op == 'A', "advanced boss trace operation");
    frame.loaded = loaded != 0;
    frame.stallord = stallord != 0;
    frame.stallord_arg0 = static_cast<std::uint8_t>(arg0);
    frame.stallord_phase = static_cast<std::uint8_t>(phase);
    frame.stallord_dead = dead != 0;
    frame.darkhammer = darkhammer != 0;
    frame.darknut_temple = darknut != 0;
    frame.darknut_type = static_cast<std::uint8_t>(type);
    frame.armogohma = armogohma != 0;
    frame.armogohma_disappear = disappear != 0;
    frame.phantom_zant = phantom != 0;
    frame.damage = damage != 0;
    frame.magic_armor = armor != 0;
    frame.clawshot_launch = clawshot != 0;
    frame.sword_cut = sword != 0;
    frame.mortal_draw = mortal != 0;
    frame.iron_boots = boots != 0;
    const auto frame_events = bank.update(frame);
    events.insert(events.end(), frame_events.begin(), frame_events.end());
  }
  return events;
}

static std::vector<DetectionEvent> replay_zant(const char* path,
                                               bool mortal_draw_only) {
  auto input = open_trace(path);
  check(input.good(), path);
  ZantAttemptBank bank(mortal_draw_only);
  std::vector<DetectionEvent> events;
  std::string line;
  while (std::getline(input, line)) {
    if (line.empty() || line[0] == '#')
      continue;
    std::istringstream row(line);
    char op;
    unsigned loaded, present, phase, action, damage, armor, cut, mortal, boots;
    check(static_cast<bool>(row >> op >> loaded >> present >> phase >> action >>
                            damage >> armor >> cut >> mortal >> boots),
          "Zant trace row");
    row >> std::ws;
    check(row.eof() && op == 'Z', "Zant trace trailing data");
    NativeSnapshot::ZantFrame frame{};
    frame.loaded = loaded != 0;
    frame.present = present != 0;
    frame.phase = static_cast<std::uint8_t>(phase);
    frame.action = static_cast<std::uint16_t>(action);
    frame.damage = damage != 0;
    frame.magic_armor = armor != 0;
    frame.sword_cut = cut != 0;
    frame.mortal_draw = mortal != 0;
    frame.iron_boots = boots != 0;
    const auto frame_events = bank.update(frame);
    events.insert(events.end(), frame_events.begin(), frame_events.end());
  }
  return events;
}

static std::vector<DetectionEvent> replay_challenge(const char* path) {
  auto input = open_trace(path);
  check(input.good(), path);
  ChallengeAttemptBank bank;
  std::vector<DetectionEvent> events;
  std::string line;
  while (std::getline(input, line)) {
    if (line.empty() || line[0] == '#')
      continue;
    std::istringstream row(line);
    char op;
    unsigned loaded;
    check(static_cast<bool>(row >> op >> loaded), "challenge trace row");
    ChallengeFrame frame{};
    frame.loaded = loaded != 0;
    if (op == 'T') {
      unsigned present, angry, field_active, return_path;
      check(static_cast<bool>(row >> present >> angry >> field_active >>
                              return_path), "Trill challenge row");
      frame.trill_present = present != 0;
      frame.trill_angry = angry != 0;
      frame.trill_field_active = field_active != 0;
      frame.trill_return_path = return_path != 0;
    } else if (op == 'G') {
      unsigned scene, present;
      std::uint32_t toss_id;
      check(static_cast<bool>(row >> scene >> present >> toss_id),
            "Goron challenge row");
      frame.goron_scene = scene != 0;
      frame.goron_actor_present = present != 0;
      if (toss_id != 0)
        frame.goron_toss_ids.push_back(toss_id);
    } else if (op == 'W') {
      unsigned scene, present, route, terminal, fire, damage, switch_37,
          game_over;
      check(static_cast<bool>(row >> scene >> present >> route >> terminal >>
                              fire >> damage >> switch_37 >> game_over),
            "wagon challenge row");
      frame.coach_scene = scene != 0;
      frame.coach_present = present != 0;
      frame.coach_route_active = route != 0;
      frame.coach_terminal_switch = terminal != 0;
      frame.coach_fire_count = fire;
      frame.coach_damage = damage;
      frame.coach_switch_37 = switch_37 != 0;
      frame.game_over = game_over != 0;
    } else if (op == 'P') {
      unsigned scene, present, stage, action, puppet_delete, second, count;
      std::uint32_t first_id;
      int puppet_health;
      check(static_cast<bool>(row >> scene >> present >> stage >> action >>
                              puppet_delete >> second >> first_id >> count >>
                              puppet_health),
            "puppet challenge row");
      frame.skull_scene = scene != 0;
      frame.skull_present = present != 0;
      frame.skull_stage = static_cast<std::uint8_t>(stage);
      frame.skull_action = static_cast<std::uint8_t>(action);
      frame.skull_puppet_delete = puppet_delete != 0;
      frame.skull_second_encounter = second != 0;
      if (genuine_puppet_death(5, static_cast<std::int16_t>(puppet_health))) {
        for (unsigned i = 0; i < count; ++i)
          frame.puppet_death_ids.push_back(first_id + i);
      }
    } else if (op == 'S') {
      unsigned scene, goal, state;
      std::uint32_t statue_id;
      check(static_cast<bool>(row >> scene >> goal >> statue_id >> state),
            "stone challenge row");
      frame.stone_scene = scene != 0;
      frame.stone_goal = goal != 0;
      if (statue_id != 0)
        frame.statues.push_back(
            {statue_id, static_cast<std::uint8_t>(state)});
    } else if (op == 'K') {
      unsigned scene, present, stage, action, puppet_delete, second, paused;
      check(static_cast<bool>(row >> scene >> present >> stage >> action >>
                              puppet_delete >> second >> paused >>
                              frame.monotonic_ms), "Skull Kid timer row");
      frame.skull_scene = scene != 0;
      frame.skull_present = present != 0;
      frame.skull_stage = static_cast<std::uint8_t>(stage);
      frame.skull_action = static_cast<std::uint8_t>(action);
      frame.skull_puppet_delete = puppet_delete != 0;
      frame.skull_second_encounter = second != 0;
      frame.paused = paused != 0;
    } else {
      check(false, "unknown challenge trace operation");
    }
    row >> std::ws;
    check(row.eof(), "challenge trace trailing data");
    const auto frame_events = bank.update(frame);
    events.insert(events.end(), frame_events.begin(), frame_events.end());
  }
  return events;
}

static std::vector<DetectionEvent> replay_v019(const char* path) {
  auto input = open_trace(path);
  check(input.good(), path);
  V019AttemptBank bank;
  std::vector<DetectionEvent> events;
  std::string line;
  while (std::getline(input, line)) {
    if (line.empty() || line[0] == '#')
      continue;
    std::istringstream row(line);
    char op;
    unsigned loaded, damage, armor, boots, sword, other, arrows, paused;
    V019Frame frame{};
    check(static_cast<bool>(
              row >> op >> loaded >> damage >> armor >> boots >> sword >>
              other >> arrows >> paused >> frame.monotonic_ms),
          "v019 trace row");
    frame.loaded = loaded != 0;
    frame.damage = damage != 0;
    frame.magic_armor = armor != 0;
    frame.iron_boots = boots != 0;
    frame.sword_cut = sword != 0;
    frame.other_attack = other != 0;
    frame.arrow_shots = arrows;
    frame.paused = paused != 0;
    if (op == 'H') {
      unsigned present;
      int actor_set;
      check(static_cast<bool>(
                row >> present >> frame.castle_action >> actor_set),
            "Hyrule Bulblin trace row");
      frame.castle_bulblin = present != 0;
      frame.castle_actor_set = static_cast<std::int8_t>(actor_set);
    } else if (op == 'P') {
      unsigned present, bottle_timer, sword_timer;
      check(static_cast<bool>(
                row >> present >> frame.puppet_action >> frame.puppet_mode >>
                frame.puppet_health >> bottle_timer >> sword_timer),
            "Puppet Zelda trace row");
      frame.puppet_zelda = present != 0;
      frame.puppet_bottle_timer =
          static_cast<std::uint8_t>(bottle_timer);
      frame.puppet_sword_timer =
          static_cast<std::uint8_t>(sword_timer);
    } else if (op == 'D') {
      unsigned present, horse;
      check(static_cast<bool>(
                row >> present >> frame.dark_rider_action >>
                frame.dark_rider_move >> horse),
            "Dark Rider trace row");
      frame.dark_rider = present != 0;
      frame.dark_rider_horse = horse != 0;
    } else if (op == 'F') {
      unsigned present;
      check(static_cast<bool>(
                row >> present >> frame.fyrus_action >> frame.fyrus_mode),
            "Fyrus trace row");
      frame.fyrus = present != 0;
    } else if (op == 'B') {
      unsigned present;
      int actor_set;
      check(static_cast<bool>(
                row >> present >> frame.fortress_action >>
                frame.fortress_health >> actor_set),
            "Fortress Bulblin trace row");
      frame.fortress_bulblin = present != 0;
      frame.fortress_actor_set = static_cast<std::int8_t>(actor_set);
    } else if (op == 'A') {
      unsigned present, action, subaction, mode, type;
      check(static_cast<bool>(
                row >> present >> action >> subaction >> mode >> type >>
                frame.aeralfos_health),
            "Aeralfos trace row");
      frame.aeralfos = present != 0;
      frame.aeralfos_action = static_cast<std::uint8_t>(action);
      frame.aeralfos_subaction = static_cast<std::uint8_t>(subaction);
      frame.aeralfos_mode = static_cast<std::uint8_t>(mode);
      frame.aeralfos_type = static_cast<std::uint8_t>(type);
    } else {
      check(false, "unknown v019 trace operation");
    }
    row >> std::ws;
    check(row.eof(), "v019 trace trailing data");
    const auto frame_events = bank.update(frame);
    events.insert(events.end(), frame_events.begin(), frame_events.end());
  }
  return events;
}

static void check_boss_attempts() {
  using B = NativeSnapshot::BossFrame;
  const B base{};
  const std::array<B, 5> positives{{
      [] { B b{}; b.diababa = true; b.action = 4; return b; }(),
      [] { B b{}; b.fyrus = true; b.action = 12; b.heavy_boots = true; return b; }(),
      [] { B b{}; b.morpheel = true; b.anim_id = 0x14; return b; }(),
      [] { B b{}; b.argorok = true; b.argorok_dead = true; return b; }(),
      [] { B b{}; b.beast_ganon = true; b.beast_ganon_dead = true; return b; }(),
  }};
  const std::array<DetectionEvent, 5> expected{
      DetectionEvent::DiababaComplete, DetectionEvent::FyrusComplete,
      DetectionEvent::MorpheelComplete, DetectionEvent::ArgorokComplete,
      DetectionEvent::BeastGanonComplete};
  for (std::size_t i = 0; i < positives.size(); ++i) {
    BossAttemptBank bank;
    bank.update(base);
    check(bank.update(positives[i]).empty(), "terminal same frame cannot arm");
    auto armed = positives[i];
    armed = {};
    if (i == 0) armed.diababa = true;
    if (i == 1) armed.fyrus = true, armed.heavy_boots = true;
    if (i == 2) armed.morpheel = true;
    if (i == 3) armed.argorok = true;
    if (i == 4) armed.beast_ganon = true;
    bank.reset();
    bank.update(base);
    check(bank.update(armed).empty(), "boss arms");
    auto terminal = positives[i];
    check(bank.update(terminal).size() == 1 &&
              bank.update(terminal).empty(), "live terminal rising edge");
    check(expected[i] == (i == 0 ? DetectionEvent::DiababaComplete :
                          i == 1 ? DetectionEvent::FyrusComplete :
                          i == 2 ? DetectionEvent::MorpheelComplete :
                          i == 3 ? DetectionEvent::ArgorokComplete :
                                   DetectionEvent::BeastGanonComplete),
          "boss event id");
  }
  {
    SpecialMappingState special;
    special.update({false, false, false, false, "F_SP109", false, false,
                    0, false, false, false, 0});
    check(special.update({false, true, false, false, "F_SP109", false, false,
                          0, false, false, false, 0}).empty(),
          "special horse arm");
    check(special.update({false, true, false, false, "F_SP109", false, false,
                          0, false, false, false, 0}).empty(),
          "special horse proc exit");
    check(special.update({false, false, true, false, "F_SP109", false, false,
                          0, false, false, false, 0}) ==
              std::vector<DetectionEvent>{DetectionEvent::EponaTamed},
          "special horse positive");
    special.reset();
    special.update({true, false, false, false, "F_SP109", false, false,
                    0, false, false, false, 0});
    special.update({false, true, false, false, "F_SP109", false, false,
                    0, false, false, false, 0});
    check(special.update({false, false, false, true, "F_SP109", false, false,
                          0, false, false, false, 0}).empty(),
          "special horse throw-off after proc exit");
    check(special.update({false, false, true, false, "F_SP109", false, false,
                          0, false, false, false, 0}).empty(),
          "special horse failed M023 rise");

    special.reset();
    special.update({true, false, false, false, "F_SP109", false, false,
                    0, false, false, false, 0});
    special.update({false, false, false, false, "F_SP109", true, false,
                    0, false, false, false, 0});
    special.update({false, false, false, false, "F_SP109", true, false,
                    1, false, false, false, 0});
    check(special.update({false, false, false, false, "F_SP109", true, false,
                          0, false, true, false, 0}) ==
              std::vector<DetectionEvent>{DetectionEvent::HaloComplete},
          "special halo positive");
    special.reset();
    special.update({true, false, false, false, "F_SP109", false, false,
                    0, false, false, false, 0});
    special.update({false, false, false, false, "F_SP109", true, false,
                    1, true, false, false, 0});
    check(special.update({false, false, false, false, "F_SP109", true, false,
                          0, false, true, false, 0}).empty(),
          "special halo T8 failure");

    special.reset();
    special.update({true, false, false, false, "F_SP116", false, false,
                    0, false, false, false, 0});
    special.update({false, false, false, false, "F_SP116", false, false,
                    0, false, false, true, 1});
    check(special.update({false, false, false, false, "F_SP116", false, false,
                          0, false, false, true, 2}) ==
              std::vector<DetectionEvent>{DetectionEvent::PuppyFetchComplete},
          "special puppy positive");
    check(special.update({false, false, false, false, "F_SP116", false, false,
                          0, false, false, true, 2}).empty(),
          "special puppy duplicate");
    special.reset();
    special.update({true, false, false, false, "F_SP116", false, false,
                    0, false, false, true, 1});
    check(special.update({false, false, false, false, "F_SP116", false, false,
                          0, false, false, true, 1}).empty(),
          "special puppy steady terminal after load");
    check(special.update({false, false, false, false, "F_SP116", false, false,
                          0, false, false, false, 1}).empty(),
          "special puppy leaves terminal");
  }
  {
    BossAttemptBank bank;
    B actor{};
    actor.diababa = true;
    bank.update(base);
    bank.update(actor);
    actor.damage = true;
    check(bank.update(actor).empty(), "damage is sticky failure");
    actor.damage = false;
    actor.action = 4;
    check(bank.update(actor).empty(), "failed damage cannot complete");
  }
  {
    BossAttemptBank bank;
    B actor{};
    actor.fyrus = true;
    actor.heavy_boots = true;
    bank.update(base);
    bank.update(actor);
    actor.heavy_boots = false;
    check(bank.update(actor).empty(), "boots restriction is sticky failure");
  }
  {
    BossAttemptBank bank;
    B actor{};
    actor.morpheel = true;
    bank.update(base);
    bank.update(actor);
    actor = {};
    check(bank.update(actor).empty(), "actor loss aborts attempt");
  }
  const std::array<const char*, 5> positive_paths{{
      "398932-positive.trace",
      "411197-positive.trace",
      "411771-positive.trace",
      "413260-positive.trace",
      "414865-positive.trace",
  }};
  const std::array<DetectionEvent, 5> fixture_events{
      DetectionEvent::DiababaComplete, DetectionEvent::FyrusComplete,
      DetectionEvent::MorpheelComplete, DetectionEvent::ArgorokComplete,
      DetectionEvent::BeastGanonComplete};
  for (std::size_t i = 0; i < positive_paths.size(); ++i) {
    const auto positive = replay_boss(
        (std::string("tests/fixtures/tp-provider/") + positive_paths[i])
            .c_str());
    check(positive == std::vector<DetectionEvent>{fixture_events[i]},
          "boss positive fixture");
  }
  const std::array<const char*, 17> negative_paths{{
      "398932-negative-actor-loss.trace",
      "398932-negative-damage.trace",
      "398932-negative-loaded.trace",
      "398932-negative-poison.trace",
      "411197-negative-actor-loss.trace",
      "411197-negative-boots.trace",
      "411197-negative-damage.trace",
      "411197-negative-loaded.trace",
      "411771-negative-actor-loss.trace",
      "411771-negative-damage.trace",
      "411771-negative-loaded.trace",
      "413260-negative-actor-loss.trace",
      "413260-negative-armor.trace",
      "413260-negative-damage.trace",
      "413260-negative-loaded.trace",
      "414865-negative-actor-loss.trace",
      "414865-negative-loaded.trace",
  }};
  for (const auto* path : negative_paths)
    check(replay_boss((std::string("tests/fixtures/tp-provider/") + path)
                          .c_str())
              .empty(),
          "boss negative fixture");
  check(replay_boss(
            "tests/fixtures/tp-provider/414865-negative-wolf.trace")
            .empty(),
        "boss wolf restriction fixture");
  const std::array<const char*, 5> v015_positive{{
      "411048-positive.trace", "411131-positive.trace",
      "411421-positive.trace", "411933-positive.trace",
      "412308-positive.trace"}};
  const std::array<DetectionEvent, 5> v015_events{
      DetectionEvent::OokComplete, DetectionEvent::DangoroComplete,
      DetectionEvent::DekuToadComplete, DetectionEvent::DeathSwordComplete,
      DetectionEvent::BlizzetaComplete};
  for (std::size_t i = 0; i < v015_positive.size(); ++i)
    check(replay_boss(
              (std::string("tests/fixtures/tp-provider/") + v015_positive[i])
                  .c_str()) == std::vector<DetectionEvent>{v015_events[i]},
          v015_positive[i]);
  const std::array<const char*, 23> v015_negative{{
      "411048-negative-limit.trace", "411048-negative-damage.trace",
      "411048-negative-loaded.trace", "411048-negative-actor-loss.trace",
      "411131-negative-limit.trace", "411131-negative-damage.trace",
      "411131-negative-loaded.trace", "411131-negative-actor-loss.trace",
      "411421-negative-bomb.trace", "411421-negative-damage.trace",
      "411421-negative-loaded.trace", "411421-negative-actor-loss.trace",
      "411933-negative-limit.trace", "411933-negative-clawshot.trace",
      "411933-negative-armor.trace", "411933-negative-damage.trace",
      "411933-negative-loaded.trace",
      "411933-negative-actor-loss.trace",
      "412308-negative-limit.trace", "412308-negative-armor.trace",
      "412308-negative-damage.trace",
      "412308-negative-loaded.trace", "412308-negative-actor-loss.trace"}};
  for (const auto* path : v015_negative)
    check(replay_boss(
              (std::string("tests/fixtures/tp-provider/") + path).c_str())
              .empty(),
          path);
  {
    const std::array<B, 5> same_frame{{
        [] { B b{}; b.ook = true; b.ook_action = 30; return b; }(),
        [] { B b{}; b.dangoro = true; b.dangoro_action = 10; return b; }(),
        [] { B b{}; b.deku_toad = true; b.deku_dead = 1; return b; }(),
        [] { B b{}; b.death_sword = true; b.death_sword_action = 20; return b; }(),
        [] { B b{}; b.blizzeta = true; b.blizzeta_action = 9; return b; }(),
    }};
    for (const auto& frame : same_frame) {
      BossAttemptBank bank;
      check(bank.update(frame).empty(),
            "terminal same frame cannot arm or unlock");
    }
  }
  {
    BossAttemptBank bank;
    B frame{};
    bank.update(frame);
    frame.dangoro = true;
    check(bank.update(frame).empty(), "Dangoro arms without pre-existing grab");
    frame.dangoro_action = 8;
    check(bank.update(frame).empty(), "Dangoro first rising grab");
    check(bank.update(frame).empty(), "Dangoro repeated grab is deduplicated");
    frame.dangoro_action = 0;
    check(bank.update(frame).empty(), "Dangoro return state");
    frame.dangoro_action = 8;
    check(bank.update(frame).empty(), "Dangoro second rising grab");
    frame.dangoro_action = 10;
    check(bank.update(frame).size() == 1, "Dangoro rising count reaches terminal");
  }
  {
    BossAttemptBank bank;
    B frame{};
    bank.update(frame);
    frame.blizzeta = true;
    check(bank.update(frame).empty(), "Blizzeta arms without pre-existing throw");
    frame.iron_ball_throws = 1;
    check(bank.update(frame).empty(), "Iron ball first rising throw");
    check(bank.update(frame).empty(), "Iron ball repeated throw is deduplicated");
    frame.iron_ball_throws = 0;
    check(bank.update(frame).empty(), "Iron ball return state");
    frame.iron_ball_throws = 1;
    check(bank.update(frame).empty(), "Iron ball second rising throw");
    frame.iron_ball_throws = 0;
    check(bank.update(frame).empty(), "Iron ball nonthrow state");
    frame.iron_ball_throws = 1;
    check(bank.update(frame).empty(), "Iron ball third rising throw");
  }
}

int main() {
  bool parsed_bool = false;
  check(parse_bool("0", parsed_bool) && !parsed_bool, "strict bool zero");
  check(parse_bool("1", parsed_bool) && parsed_bool, "strict bool one");
  check(!parse_bool("2", parsed_bool), "strict bool rejects two");
  std::uint64_t parsed_u64 = 0;
  check(parse_uint64("18446744073709551615", parsed_u64),
        "strict uint64 maximum");
  check(!parse_uint64("18446744073709551616", parsed_u64),
        "strict uint64 overflow");
  const auto fixture = [](unsigned id, const char* suffix) {
    return replay_batch_fixture(
        (std::string("tests/fixtures/tp-provider/") + std::to_string(id) +
         suffix).c_str(), id);
  };
  check(fixture(398931, "-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::GhostRatsComplete},
        "398931 positive");
  check(fixture(398931, "-negative.trace").empty(), "398931 negative");
  check(fixture(417742, "-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::FireAndFlameComplete},
        "417742 positive");
  for (const auto* suffix : {"-negative.trace", "-negative-shield.trace",
                             "-negative-load.trace"})
    check(fixture(417742, suffix).empty(), "417742 negative");
  check(fixture(419978, "-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::FortressKeyComplete},
        "419978 positive");
  check(fixture(419982, "-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::FlightByFowlComplete},
        "419982 positive");
  check(fixture(420002, "-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::IzaPaidComplete},
        "420002 positive");
  check(fixture(419977, "-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::EponaTamed},
        "419977 positive");
  check(fixture(419979, "-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::HaloComplete},
        "419979 positive");
  check(fixture(419997, "-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::PuppyFetchComplete},
        "419997 positive");
  for (const auto id : {419978u, 419982u, 420002u, 419977u, 419979u,
                        419997u})
    for (const auto* suffix : {"-negative.trace", "-negative-load.trace"})
      check(fixture(id, suffix).empty(),
            (std::to_string(id) + suffix + " negative").c_str());
  check(fixture(419978, "-negative-alert.trace").empty(), "419978 alert");
  check(fixture(419982, "-negative-item.trace").empty(), "419982 item");
  check(fixture(420002, "-negative-immediate-payment.trace").empty(),
        "420002 immediate payment");
  check(fixture(419979, "-negative-hawkeye.trace").empty(), "419979 hawkeye");
  check(fixture(419979, "-negative-second-shot.trace").empty(),
        "419979 second shot");
  check(fixture(419997, "-negative-room1.trace").empty(), "419997 room");
  check(fixture(420679, "-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::TimedBulblinComplete},
        "420679 positive");
  check(fixture(420679, "-negative.trace").empty(), "420679 negative");
  check(fixture(420680, "-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::BridgeDuelComplete},
        "420680 positive");
  check(fixture(420680, "-negative.trace").empty(), "420680 negative");
  check(replay_batch_fixture("tests/fixtures/tp-provider/398929-positive.trace",
                             398929) ==
            std::vector<DetectionEvent>{}, "398929 positive");
  check(replay_batch_fixture("tests/fixtures/tp-provider/398929-negative.trace",
                             398929).empty(), "398929 negative");
  check(replay_batch_fixture(
            "tests/fixtures/tp-provider/398929-negative-boomerang.trace",
            398929).empty(), "398929 boomerang negative");
  check(replay_batch_fixture("tests/fixtures/tp-provider/411907-positive.trace",
                             411907) ==
            std::vector<DetectionEvent>{DetectionEvent::MorpheelSwitchComplete},
        "411907 positive");
  check(replay_batch_fixture("tests/fixtures/tp-provider/411907-negative.trace",
                             411907).empty(), "411907 negative");
  for (const auto* id : {"413343", "413344", "415258"})
    check(replay_batch_fixture(
              (std::string("tests/fixtures/tp-provider/") + id +
               "-positive.trace").c_str(), std::stoul(id)).empty(),
          "persistent positive");
  for (const auto* id : {"413343", "413344", "415258"})
    check(replay_batch_fixture(
              (std::string("tests/fixtures/tp-provider/") + id +
               "-negative.trace").c_str(), std::stoul(id)).empty(),
          "persistent negative");
  check(replay_batch_fixture("tests/fixtures/tp-provider/417407-positive.trace",
                             417407) ==
            std::vector<DetectionEvent>{DetectionEvent::PrettyGoodComplete},
        "417407 positive");
  check(replay_batch_fixture("tests/fixtures/tp-provider/417407-negative.trace",
                             417407).empty(), "417407 negative");
  check(replay_batch_fixture("tests/fixtures/tp-provider/417540-positive.trace",
                             417540) ==
            std::vector<DetectionEvent>{DetectionEvent::LostPostComplete},
        "417540 positive");
  check(replay_batch_fixture("tests/fixtures/tp-provider/417540-negative.trace",
                             417540).empty(), "417540 negative");
  {
    LostPostState state;
    for (std::uint8_t i = 0; i < 5; ++i)
      check(state.update({static_cast<std::uint8_t>(1u << i), false}).empty(),
            "lost Post six-key progress");
    check(state.update({1u << 5, false}) ==
              std::vector<DetectionEvent>{DetectionEvent::LostPostComplete},
          "lost Post sixth key completion");
    check(state.update({1, false}).empty(), "lost Post duplicate");
    state.reset();
    check(state.update({0x3f, true}).empty(), "lost Post load reset");
    check(state.update({0x3f, false}).size() == 1, "lost Post completion");
  }
  check(genuine_puppet_death(5, 0), "genuine puppet combat death");
  check(!genuine_puppet_death(5, -10), "forced puppet cleanup");
  check(!genuine_puppet_death(4, 0), "nonterminal puppet action");
  check(puppet_zelda_terminal(5, 10, 0),
        "Puppet Zelda mode 10 terminal");
  check(puppet_zelda_terminal(5, 11, -1),
        "Puppet Zelda mode 11 terminal");
  check(!puppet_zelda_terminal(5, 9, 0),
        "Puppet Zelda nonterminal mode");
  check(fortress_bulblin_terminal(21, 0),
        "Fortress Bulblin combat death");
  check(!fortress_bulblin_terminal(47, 0),
        "Fortress Bulblin rejects castle terminal");
  check(aeralfos_terminal(0, 1, 4, 0),
        "Aeralfos miniboss combat death");
  check(!aeralfos_terminal(1, 1, 4, 0),
        "Aeralfos rejects non-miniboss type");
  check(!created_player_bomb(nullptr), "null bomb return slot");
  fopAc_ac_c* no_bomb = nullptr;
  check(!created_player_bomb(&no_bomb), "null bomb return value");
  auto* bomb = reinterpret_cast<fopAc_ac_c*>(1);
  check(created_player_bomb(&bomb), "nonnull bomb return value");
  check_boss_attempts();
  ProviderCore p(
      "game", "v1", {"edge", "open"}, {"state", "armed", true, false}, {"attempt", "run"});
  check(p.enqueue(event(1, EventKind::Edge, "open")), "enqueue edge");
  check(p.update(snap("armed")), "ordered frame");
  auto facts = p.drain_facts();
  check(facts.size() == 2, "edge event and enabled state");

  check(p.enqueue(event(2, EventKind::AttemptBegin, "run")), "begin");
  check(p.enqueue(event(3, EventKind::AttemptComplete, "run")), "complete");
  check(p.update(snap({}, "run", "proof")), "complete frame");
  check(p.drain_facts().size() == 1, "one attempt fact");
  check(p.enqueue(event(4, EventKind::AttemptBegin, "run")), "begin 2");
  check(p.enqueue(event(5, EventKind::AttemptFail, "run")), "fail");
  check(p.update(snap({}, "run")), "failed attempt");
  check(p.drain_facts().empty(), "failed emits nothing");
  check(p.enqueue(event(6, EventKind::AttemptBegin, "run")), "begin 3");
  check(p.update(snap("armed", "run", "loaded", 0, true)), "save-load abandonment");
  check(p.drain_facts().empty(), "save-load emits nothing");
  check(p.reset_generation(1), "generation reset");
  check(p.enqueue(event(1, EventKind::AttemptBegin, "run", 1)), "new generation");
  check(p.update(snap({}, "run", "ok", 1)), "new generation update");
  check(p.enqueue(event(2, EventKind::AttemptComplete, "run", 1)),
        "queued before generation reset");
  check(p.reset_generation(2), "abandon active generation");
  check(p.update(snap({}, {}, "after reset", 2)), "empty frame after reset");
  check(p.drain_facts().empty(), "generation reset discards queued event");
  check(!p.reset_generation(2) && p.failed(), "non-increasing generation fails closed");

  ProviderCore disabled("game", "v1", {}, {"state", "armed", false, false});
  check(disabled.update(snap("armed")), "disabled state update");
  check(disabled.drain_facts().empty(), "disabled state emits nothing");
  ProviderCore load_state("game", "v1", {}, {"state", "armed", true, true});
  check(load_state.update(snap("armed", {}, "loaded", 0, true)), "allow state on load");
  check(load_state.drain_facts().size() == 1, "allowed load state fact");

  ProviderCore d("game", "v1", {"edge", "open"});
  check(d.enqueue(event(1, EventKind::Edge, "open")), "dedup first");
  check(d.update(snap({}, {}, "x")), "dedup update 1");
  auto f1 = d.drain_facts();
  check(d.enqueue(event(2, EventKind::Edge, "open")), "dedup second");
  check(d.update(snap({}, {}, "x")), "dedup update 2");
  check(d.drain_facts().empty(), "dedup");
  ProviderCore invalid("g", "v");
  check(!invalid.enqueue(event(2, EventKind::Edge, "x")), "nonmonotone sequence");
  ProviderCore overflow("g", "v", {"edge", "x"});
  for (std::uint64_t i = 1; i <= kMaxQueuedEvents; ++i)
    check(overflow.enqueue(event(i, EventKind::Edge, "x")), "queue capacity");
  check(!overflow.enqueue(event(65, EventKind::Edge, "x")) && overflow.failed(),
        "queue overflow");
  ProviderCore bad("g", "v");
  check(bad.enqueue(event(1, EventKind::Edge, "x")), "bad setup");
  check(!bad.update(snap({}, {}, std::string(8193, 'x'))) && bad.failed(), "oversized evidence");
  ProviderCore nonprint("g", "v");
  check(!nonprint.enqueue(event(1, EventKind::Edge, "bad\n")) && nonprint.failed(),
        "nonprint event");
  ProviderCore mismatch("g", "v");
  check(!mismatch.enqueue(event(1, EventKind::Edge, "x", 1)) && mismatch.failed(),
        "generation mismatch");
  ProviderCore incomplete("g", "v", {"fact", ""});
  check(incomplete.failed(), "incomplete rule");
  ProviderCore no_edge("g", "v");
  check(no_edge.enqueue(event(1, EventKind::Edge, "open")), "unconfigured edge enqueue");
  check(!no_edge.update(snap()) && no_edge.drain_facts().empty(),
        "unconfigured edge fails closed");
  ProviderCore wrong_edge("g", "v", {"fact", "open"});
  check(wrong_edge.enqueue(event(1, EventKind::Edge, "closed")), "wrong edge enqueue");
  check(!wrong_edge.update(snap()) && wrong_edge.drain_facts().empty(),
        "wrong edge fails closed");
  for (const EventKind kind :
       {EventKind::AttemptBegin, EventKind::AttemptComplete, EventKind::AttemptFail}) {
    ProviderCore no_attempt("g", "v");
    check(no_attempt.enqueue(event(1, kind, "run")), "unconfigured attempt enqueue");
    check(!no_attempt.update(snap({}, "run")) && no_attempt.drain_facts().empty(),
          "unconfigured attempt fails closed");
  }
  ProviderCore contrad("g", "v");
  check(contrad.enqueue(event(1, EventKind::AttemptBegin, "run")), "contradiction begin");
  check(contrad.enqueue(event(2, EventKind::AttemptComplete, "other")), "contradiction complete");
  check(!contrad.update(snap({}, "other")) && contrad.drain_facts().empty(),
        "contradictory snapshot");
  ProviderCore rollback("g", "v", {"edge", "open"}, {}, {"attempt", "run"});
  check(rollback.enqueue(event(1, EventKind::Edge, "open")), "rollback edge");
  check(rollback.enqueue(event(2, EventKind::AttemptComplete, "run")), "rollback invalid");
  check(!rollback.update(snap({}, "run")) && rollback.drain_facts().empty(),
        "invalid frame rolls back facts");
  auto fingerprint = [](std::string game, std::string version, std::string fact,
                        std::string evidence, std::string attempt) {
    ProviderCore x(std::move(game), std::move(version), {}, {}, {std::move(fact), attempt});
    check(x.enqueue(event(1, EventKind::AttemptBegin, attempt)), "fingerprint begin");
    check(x.enqueue(event(2, EventKind::AttemptComplete, attempt)), "fingerprint complete");
    check(x.update(snap({}, attempt, evidence)), "fingerprint update");
    auto out = x.drain_facts();
    check(out.size() == 1, "fingerprint fact");
    return out[0].fingerprint;
  };
  const auto base = fingerprint("g", "v", "f", "e", "a");
  check(same(base, fingerprint("g", "v", "f", "e", "a")), "fingerprint stable");
  check(!same(base, fingerprint("g2", "v", "f", "e", "a")), "game hash framed");
  check(!same(base, fingerprint("g", "v2", "f", "e", "a")), "provider version framed");
  check(!same(base, fingerprint("g", "v", "f2", "e", "a")), "fact id framed");
  check(!same(base, fingerprint("g", "v", "f", "e2", "a")), "evidence framed");
  check(!same(base, fingerprint("g", "v", "f", "e", "a2")), "attempt id framed");
  check(f1.size() == 1, "dedup source fact");

  auto slingshot = replay("tests/fixtures/tp-provider/416971-positive.trace");
  check(slingshot.last.save_loaded &&
            has_persistent_state(slingshot.last.persistent_states,
                                 PersistentState::Slingshot),
        "slingshot state positive");
  auto title_slingshot =
      replay("tests/fixtures/tp-provider/416971-negative-title.trace");
  check(!has_persistent_state(title_slingshot.last.persistent_states,
                              PersistentState::Slingshot) &&
            title_slingshot.events.empty(),
        "title demo is not gameplay");

  check_events(replay("tests/fixtures/tp-provider/417419-positive.trace"),
               {DetectionEvent::GanondorfFinished}, "finish edge positive");
  check_events(replay("tests/fixtures/tp-provider/417419-negative.trace"), {},
               "finish edge negative");
  check_events(replay("tests/fixtures/tp-provider/412791-positive.trace"),
               {DetectionEvent::ArmogohmaEyeSmash}, "armogohma eye smash");
  check_events(replay("tests/fixtures/tp-provider/412791-negative-loaded.trace"),
               {}, "armogohma loaded baseline");
  check_events(replay("tests/fixtures/tp-provider/417530-positive.trace"),
               {DetectionEvent::GanondorfFishingDistraction},
               "fishing distraction 3000ms");
  check_events(replay("tests/fixtures/tp-provider/417530-negative-2999.trace"),
               {}, "fishing distraction 2999ms");
  check_events(replay("tests/fixtures/tp-provider/417530-negative-pause.trace"),
               {}, "fishing distraction excludes paused time");
  check_events(replay("tests/fixtures/tp-provider/417530-negative-release.trace"),
               {}, "fishing distraction release resets timer");
  check_events(replay("tests/fixtures/tp-provider/417530-negative-loaded.trace"),
               {}, "fishing distraction load baseline");
  check_events(replay("tests/fixtures/tp-provider/420015-positive.trace"),
               {DetectionEvent::GanondorfFinished,
                DetectionEvent::HeartOfGold},
               "heart of gold");
  check_events(replay("tests/fixtures/tp-provider/420015-negative-armor.trace"),
               {DetectionEvent::GanondorfFinished}, "heart of gold armor");
  check_events(replay("tests/fixtures/tp-provider/420015-negative-hearts.trace"),
               {DetectionEvent::GanondorfFinished}, "heart of gold hearts");
  check_events(replay("tests/fixtures/tp-provider/420015-negative-bottles.trace"),
               {DetectionEvent::GanondorfFinished}, "heart of gold bottles");
  check_events(replay("tests/fixtures/tp-provider/420015-negative-loaded.trace"),
               {}, "heart of gold load baseline");
  check_events(replay("tests/fixtures/tp-provider/420690-positive.trace"),
               {DetectionEvent::GanondorfFinished,
                DetectionEvent::PowerOfGold},
               "power of gold");
  check_events(replay("tests/fixtures/tp-provider/420690-negative-rupees.trace"),
               {DetectionEvent::GanondorfFinished}, "power of gold rupees");
  check_events(replay("tests/fixtures/tp-provider/420690-negative-armor.trace"),
               {DetectionEvent::GanondorfFinished}, "power of gold armor");
  check_events(replay("tests/fixtures/tp-provider/420690-negative-loaded.trace"),
               {}, "power of gold load baseline");

  auto bottles = replay("tests/fixtures/tp-provider/419975-positive.trace");
  check(bottles.last.save_loaded &&
            has_persistent_state(bottles.last.persistent_states,
                                 PersistentState::AllBottles),
        "bottle collection positive");
  check(!has_persistent_state(
            replay("tests/fixtures/tp-provider/419975-negative.trace")
                .last.persistent_states,
            PersistentState::AllBottles),
        "bottle collection negative");

  const auto persistent_positive =
      replay("tests/fixtures/tp-provider/persistent-positive.trace");
  const auto persistent_negative =
      replay("tests/fixtures/tp-provider/persistent-negative.trace");
  for (std::uint8_t bit =
           static_cast<std::uint8_t>(PersistentState::FaronLight);
       bit < static_cast<std::uint8_t>(PersistentState::HyruleCastleTreasureRoom);
       ++bit) {
    const auto state = static_cast<PersistentState>(bit);
    check(has_persistent_state(persistent_positive.last.persistent_states,
                               state),
          "persistent state positive");
    check(!has_persistent_state(persistent_negative.last.persistent_states,
                                state),
          "persistent state negative");
  }
  const auto treasure_positive =
      replay("tests/fixtures/tp-provider/420007-positive.trace");
  const auto treasure_negative =
      replay("tests/fixtures/tp-provider/420007-negative.trace");
  check(has_persistent_state(treasure_positive.last.persistent_states,
                             PersistentState::HyruleCastleTreasureRoom),
        "treasure room positive");
  check(!has_persistent_state(treasure_negative.last.persistent_states,
                              PersistentState::HyruleCastleTreasureRoom),
        "treasure room negative");
  const auto dungeon_positive =
      replay("tests/fixtures/tp-provider/dungeon-chests-positive.trace");
  const auto dungeon_negative =
      replay("tests/fixtures/tp-provider/dungeon-chests-negative.trace");
  for (std::size_t i = 0; i < 9; ++i) {
    const auto state = static_cast<PersistentState>(55 + i);
    check(has_persistent_state(dungeon_positive.last.persistent_states, state),
          "dungeon chest positive");
    check(!has_persistent_state(dungeon_negative.frames[i].persistent_states,
                                state),
          "dungeon chest one missing negative");
  }

  check_events(replay("tests/fixtures/tp-provider/419983-positive.trace"),
               {DetectionEvent::BalloonScoreReached},
               "balloon score edge positive");
  check_events(
      replay("tests/fixtures/tp-provider/419983-negative-loaded.trace"), {},
      "loaded high score is not a new score");

  check_events(
      replay("tests/fixtures/tp-provider/422648-positive.trace"),
      {DetectionEvent::GoatHerdingUnderOneMinute},
      "goat herding timer positive");
  check_events(
      replay("tests/fixtures/tp-provider/422648-negative.trace"), {},
      "goat herding timer negative");

  check_events(
      replay("tests/fixtures/tp-provider/419980-positive.trace"),
      {DetectionEvent::RapidRideScoreReached},
      "rapid ride score positive");
  check_events(
      replay("tests/fixtures/tp-provider/419980-negative.trace"), {},
      "rapid ride score negative");

  check_events(
      replay("tests/fixtures/tp-provider/fishing-catches-positive.trace"),
      {DetectionEvent::SkullfishCaught, DetectionEvent::BombfishCaught,
       DetectionEvent::RupeeBagCaught, DetectionEvent::EmptyCanCaught,
       DetectionEvent::TwigCaught, DetectionEvent::WheelCaught},
      "fishing catches positive");
  check_events(
      replay("tests/fixtures/tp-provider/fishing-catches-negative.trace"), {},
      "fishing catches negative");
  check_events(replay("tests/fixtures/tp-provider/421917-positive.trace"),
               {DetectionEvent::RecordBassCaught}, "record bass");
  check_events(replay("tests/fixtures/tp-provider/421917-negative.trace"),
               {}, "record bass negative");
  check_events(replay("tests/fixtures/tp-provider/421918-positive.trace"),
               {DetectionEvent::RecordCatfishCaught}, "record catfish");
  check_events(replay("tests/fixtures/tp-provider/421918-negative.trace"),
               {}, "record catfish negative");
  check_events(replay("tests/fixtures/tp-provider/421919-positive.trace"),
               {DetectionEvent::RecordPikeCaught}, "record pike");
  check_events(replay("tests/fixtures/tp-provider/421919-negative.trace"),
               {}, "record pike negative");
  check_events(replay("tests/fixtures/tp-provider/421920-positive.trace"),
               {DetectionEvent::RecordLoachCaught}, "record loach");
  check_events(replay("tests/fixtures/tp-provider/421920-negative.trace"),
               {}, "record loach negative");
  check_events(replay("tests/fixtures/tp-provider/422209-positive.trace"),
               {DetectionEvent::LoachReleased}, "loach release");
  check_events(replay("tests/fixtures/tp-provider/422209-negative.trace"),
               {}, "loach release negative");
  check_events(replay("tests/fixtures/tp-provider/422210-positive.trace"),
               {DetectionEvent::LureHeartCaught}, "lure heart");
  check_events(replay("tests/fixtures/tp-provider/422210-negative.trace"),
               {}, "lure heart negative");
  check_events(replay("tests/fixtures/tp-provider/419985-positive.trace"),
               {DetectionEvent::PuppyCarried}, "puppy carry");
  check_events(replay("tests/fixtures/tp-provider/419985-negative-loaded.trace"),
               {}, "puppy load suppression");
  check_events(replay("tests/fixtures/tp-provider/419988-positive.trace"),
               {DetectionEvent::CuccoControlled}, "cucco control");
  check_events(replay("tests/fixtures/tp-provider/419988-negative-loaded.trace"),
               {}, "cucco load suppression");
  check(replay_batch_fixture(
            "tests/fixtures/tp-provider/422650-positive.trace", 422650) ==
            std::vector<DetectionEvent>{DetectionEvent::CuccosComplete},
        "cucco aggregate positive fixture");
  check(replay_batch_fixture(
            "tests/fixtures/tp-provider/422650-negative.trace", 422650)
            .empty(),
        "cucco aggregate negative fixture");
  check_events(replay("tests/fixtures/tp-provider/413342-positive.trace"),
               {DetectionEvent::BarnesWaterDrop}, "Barnes water drop");
  check_events(replay("tests/fixtures/tp-provider/413342-negative.trace"),
               {}, "Barnes water drop negative");
  check_events(
      replay("tests/fixtures/tp-provider/413342-negative-actor-loss.trace"),
      {}, "Barnes actor loss resets timer latch");
  check_events(replay("tests/fixtures/tp-provider/413342-negative-loaded.trace"),
               {}, "Barnes load suppresses timer edge");
  check_events(replay("tests/fixtures/tp-provider/420005-positive.trace"),
               {DetectionEvent::GoldenCuccoMessage}, "golden Cucco message");
  check_events(replay("tests/fixtures/tp-provider/420005-negative.trace"),
               {}, "golden Cucco message negative");
  check_events(replay("tests/fixtures/tp-provider/422705-positive.trace"),
               {DetectionEvent::HenaEjection}, "Hena ejection");
  check_events(replay("tests/fixtures/tp-provider/422705-negative.trace"),
               {}, "Hena ejection negative");
  const auto grotto = replay("tests/fixtures/tp-provider/419989-positive.trace");
  check(has_persistent_state(grotto.last.persistent_states,
                             PersistentState::GrottoPots) &&
            grotto.last.save_loaded,
        "grotto pots durable");
  check(!has_persistent_state(
            replay("tests/fixtures/tp-provider/419989-negative.trace")
                .last.persistent_states,
            PersistentState::GrottoPots),
        "grotto pots negative");
  check(has_persistent_state(
            replay("tests/fixtures/tp-provider/420003-positive.trace")
                .last.persistent_states,
            PersistentState::HenaFishingFlags),
        "Hena fishing flags durable");
  check(!has_persistent_state(
            replay("tests/fixtures/tp-provider/420003-negative.trace")
                .last.persistent_states,
            PersistentState::HenaFishingFlags),
        "Hena fishing flags negative");
  check_events(replay("tests/fixtures/tp-provider/422669-positive.trace"),
               {DetectionEvent::SecondBootCaught}, "second boot");
  check_events(replay("tests/fixtures/tp-provider/422669-negative.trace"),
               {}, "boot session negative");

  check_events(
      replay("tests/fixtures/tp-provider/421546-positive.trace"),
      {DetectionEvent::GanondorfDuelBegin,
       DetectionEvent::GanondorfFinished,
       DetectionEvent::GanondorfDuelComplete},
      "restricted duel positive");
  check_events(
      replay("tests/fixtures/tp-provider/421546-negative-damage.trace"),
      {DetectionEvent::GanondorfDuelBegin,
       DetectionEvent::GanondorfDuelFail,
       DetectionEvent::GanondorfFinished},
      "restricted duel damage");
  check_events(
      replay("tests/fixtures/tp-provider/421546-negative-armor.trace"),
      {DetectionEvent::GanondorfDuelBegin,
       DetectionEvent::GanondorfDuelFail},
      "restricted duel armor");
  check_events(
      replay("tests/fixtures/tp-provider/421546-negative-abandon.trace"),
      {DetectionEvent::GanondorfDuelBegin,
       DetectionEvent::GanondorfDuelFail},
      "restricted duel abandon");

  check(replay_milestone(
            "tests/fixtures/tp-provider/419991-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::TrillNestegg},
        "Trill nestegg positive");
  check(replay_milestone(
            "tests/fixtures/tp-provider/419991-negative-payment.trace")
            .empty(),
        "Trill nestegg payment negative");
  check(replay_milestone(
            "tests/fixtures/tp-provider/419991-negative-price.trace")
            .empty(),
        "Trill nestegg price negative");
  check(replay_milestone(
            "tests/fixtures/tp-provider/419992-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::TrillOneRupee},
        "Trill one rupee positive");
  check(replay_milestone(
            "tests/fixtures/tp-provider/419992-negative-payment.trace")
            .empty(),
        "Trill one rupee payment negative");
  check(replay_milestone(
            "tests/fixtures/tp-provider/419992-negative-price.trace")
            .empty(),
        "Trill one rupee price negative");
  check(replay_milestone(
            "tests/fixtures/tp-provider/419993-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::TrillPeace},
        "Trill peace positive");
  check(replay_milestone(
            "tests/fixtures/tp-provider/419993-negative-no-attack.trace")
            .empty(),
        "Trill peace requires attack");
  check(replay_milestone(
            "tests/fixtures/tp-provider/419993-negative-wrong-payment.trace")
            .empty(),
        "Trill peace exact payment");
  check(replay_milestone(
            "tests/fixtures/tp-provider/419993-negative-loaded.trace")
            .empty(),
        "Trill peace load baseline");
  check(replay_milestone(
            "tests/fixtures/tp-provider/449436-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::PumpkinRegrown},
        "Pumpkin regrow positive");
  check(replay_milestone(
            "tests/fixtures/tp-provider/449436-negative-type.trace")
            .empty(),
        "Pumpkin type negative");
  check(replay_milestone(
            "tests/fixtures/tp-provider/449436-negative-actor-loss.trace")
            .empty(),
        "Pumpkin actor loss reset");
  check(replay_milestone(
            "tests/fixtures/tp-provider/449436-negative-loaded.trace")
            .empty(),
        "Pumpkin load baseline");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/411947-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::StallordCleanComplete},
        "Stallord advanced positive");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/411947-negative-damage.trace").empty(),
        "Stallord advanced damage");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/411947-negative-loaded.trace").empty(),
        "Stallord advanced load");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/412026-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::DarkhammerCleanComplete},
        "Darkhammer advanced positive");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/412026-negative-clawshot.trace").empty(),
        "Darkhammer advanced clawshot");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/412026-negative-loaded.trace").empty(),
        "Darkhammer advanced load");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/412759-positive.trace") ==
            std::vector<DetectionEvent>{
                DetectionEvent::TempleOfTimeDarknutComplete},
        "Temple of Time Darknut advanced positive");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/412759-negative-boots.trace").empty(),
        "Temple of Time Darknut boots");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/412759-negative-type.trace").empty(),
        "Temple of Time Darknut type");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/412759-negative-loaded.trace").empty(),
        "Temple of Time Darknut load");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/412792-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::ArmogohmaCleanComplete},
        "Armogohma advanced positive");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/412792-negative-sword.trace").empty(),
        "Armogohma advanced sword");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/412792-negative-loaded.trace").empty(),
        "Armogohma advanced load");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/413435-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::PhantomZantCleanComplete},
        "Phantom Zant advanced positive");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/413435-negative-sword.trace").empty(),
        "Phantom Zant advanced sword");
  check(replay_advanced_boss(
            "tests/fixtures/tp-provider/413435-negative-loaded.trace").empty(),
        "Phantom Zant advanced load");
  check(replay_zant("tests/fixtures/tp-provider/413440-positive.trace", false) ==
            std::vector<DetectionEvent>{DetectionEvent::ZantAllFormsComplete},
        "Zant all forms positive");
  for (const char* suffix : {"damage", "armor", "loaded", "actor-loss",
                             "phase-skip", "phase-regress",
                             "terminal-same-frame"})
    check(replay_zant((std::string("tests/fixtures/tp-provider/413440-negative-") +
                       suffix + ".trace").c_str(), false).empty(),
          "Zant all forms negative");
  check(replay_zant("tests/fixtures/tp-provider/413441-positive.trace", true) ==
            std::vector<DetectionEvent>{DetectionEvent::ZantMortalDrawComplete},
        "Zant Mortal Draw positive");
  for (const char* suffix : {"damage", "armor", "boots-loss", "wrong-sword",
                             "no-mortal", "actor-loss", "terminal-same-frame"})
    check(replay_zant((std::string("tests/fixtures/tp-provider/413441-negative-") +
                       suffix + ".trace").c_str(), true).empty(),
          "Zant Mortal Draw negative");
  check(replay_challenge("tests/fixtures/tp-provider/419990-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::TrillGuestDismissed},
        "Trill guest positive");
  for (const char* suffix : {"load", "actor-loss", "dialogue"})
    check(replay_challenge(
              (std::string("tests/fixtures/tp-provider/419990-negative-") +
               suffix + ".trace").c_str()).empty(), "Trill guest negative");
  check(replay_challenge(
            "tests/fixtures/tp-provider/420682-positive-gap.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::RollingGoronsComplete},
        "rolling Gorons positive");
  for (const char* suffix : {"duplicate", "scene-loss", "load"})
    check(replay_challenge(
              (std::string("tests/fixtures/tp-provider/420682-negative-") +
               suffix + ".trace").c_str()).empty(), "rolling Gorons negative");
  check(replay_challenge(
            "tests/fixtures/tp-provider/420686-positive-route-rise.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::WagonCleanComplete},
        "wagon positive");
  for (const char* suffix : {"fire", "damage", "switch", "game-over", "load",
                             "actor-loss", "terminal-same-frame"})
    check(replay_challenge(
              (std::string("tests/fixtures/tp-provider/420686-negative-") +
               suffix + ".trace").c_str()).empty(), "wagon negative");
  check(replay_challenge("tests/fixtures/tp-provider/420687-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::PuppetHundredComplete},
        "puppet hundred positive");
  for (const char* suffix : {"stage1-action6", "forced-cleanup", "scene-loss",
                             "load", "duplicate"})
    check(replay_challenge(
              (std::string("tests/fixtures/tp-provider/420687-negative-") +
               suffix + ".trace").c_str()).empty(), "puppet hundred negative");
  check(replay_challenge("tests/fixtures/tp-provider/420688-positive.trace") ==
            std::vector<DetectionEvent>{DetectionEvent::StonePuzzleTwelveComplete},
        "stone puzzle positive");
  for (const char* suffix : {"11", "13", "repeated-5", "load",
                             "actor-recreation", "terminal-same-frame"})
    check(replay_challenge(
              (std::string("tests/fixtures/tp-provider/420688-negative-") +
               suffix + ".trace").c_str()).empty(), "stone puzzle negative");
  check(replay_challenge(
            "tests/fixtures/tp-provider/421645-positive-boundary.trace") ==
            std::vector<DetectionEvent>{
                DetectionEvent::SkullKidFirstTimedComplete},
        "Skull Kid first timer positive");
  check(replay_challenge(
            "tests/fixtures/tp-provider/421645-positive-paused.trace") ==
            std::vector<DetectionEvent>{
                DetectionEvent::SkullKidFirstTimedComplete},
        "Skull Kid paused timer positive");
  check(replay_challenge(
            "tests/fixtures/tp-provider/421793-positive-boundary.trace") ==
            std::vector<DetectionEvent>{
                DetectionEvent::SkullKidSecondTimedComplete},
        "Skull Kid second timer positive");
  for (const auto id : {"421645", "421793"})
    for (const char* suffix : {"over", "load", "scene-loss",
                               "stage1-action6", "terminal-same-frame"})
      check(replay_challenge(
                (std::string("tests/fixtures/tp-provider/") + id +
                 "-negative-" + suffix + ".trace").c_str()).empty(),
            "Skull Kid timer negative");
  check(replay_v019("tests/fixtures/tp-provider/413712-positive.trace") ==
            std::vector<DetectionEvent>{
                DetectionEvent::HyruleCastleBulblinBootsComplete},
        "Hyrule Castle Bulblin positive");
  for (const char* suffix : {"damage", "armor", "boots-loss",
                             "other-attack", "load", "actor-loss",
                             "terminal-same-frame"})
    check(replay_v019(
              (std::string("tests/fixtures/tp-provider/413712-negative-") +
               suffix + ".trace").c_str()).empty(),
          "Hyrule Castle Bulblin negative");
  check(replay_v019("tests/fixtures/tp-provider/414840-positive.trace") ==
            std::vector<DetectionEvent>{
                DetectionEvent::PuppetZeldaBottleComplete},
        "Puppet Zelda positive");
  for (const char* suffix : {"damage", "armor", "sword", "other-attack",
                             "no-bottle", "load", "actor-loss",
                             "terminal-same-frame"})
    check(replay_v019(
              (std::string("tests/fixtures/tp-provider/414840-negative-") +
               suffix + ".trace").c_str()).empty(),
          "Puppet Zelda negative");
  check(replay_v019(
            "tests/fixtures/tp-provider/414841-positive-boundary.trace") ==
            std::vector<DetectionEvent>{
                DetectionEvent::DarkRiderTimedComplete},
        "Dark Rider boundary positive");
  check(replay_v019(
            "tests/fixtures/tp-provider/414841-positive-paused.trace") ==
            std::vector<DetectionEvent>{
                DetectionEvent::DarkRiderTimedComplete},
        "Dark Rider paused positive");
  for (const char* suffix : {"over", "load", "actor-loss",
                             "terminal-same-frame"})
    check(replay_v019(
              (std::string("tests/fixtures/tp-provider/414841-negative-") +
               suffix + ".trace").c_str()).empty(),
          "Dark Rider negative");
  check(replay_v019("tests/fixtures/tp-provider/420684-positive.trace") ==
            std::vector<DetectionEvent>{
                DetectionEvent::FyrusThreeArrowsComplete},
        "Fyrus three arrows positive");
  for (const char* suffix : {"damage", "armor", "two-arrows",
                             "four-arrows", "load", "actor-loss",
                             "terminal-same-frame"})
    check(replay_v019(
              (std::string("tests/fixtures/tp-provider/420684-negative-") +
               suffix + ".trace").c_str()).empty(),
          "Fyrus three arrows negative");
  check(replay_v019("tests/fixtures/tp-provider/420689-positive.trace") ==
            std::vector<DetectionEvent>{
                DetectionEvent::FortressBulblinCleanComplete},
        "Fortress Bulblin positive");
  for (const char* suffix : {"damage", "armor", "wrong-actor-set",
                             "load", "actor-loss", "terminal-same-frame"})
    check(replay_v019(
              (std::string("tests/fixtures/tp-provider/420689-negative-") +
               suffix + ".trace").c_str()).empty(),
          "Fortress Bulblin negative");
  check(replay_v019("tests/fixtures/tp-provider/421547-positive.trace") ==
            std::vector<DetectionEvent>{
                DetectionEvent::AeralfosCleanComplete},
        "Aeralfos positive");
  for (const char* suffix : {"damage", "armor", "wrong-type", "load",
                             "actor-loss", "terminal-same-frame"})
    check(replay_v019(
              (std::string("tests/fixtures/tp-provider/421547-negative-") +
               suffix + ".trace").c_str()).empty(),
          "Aeralfos negative");
  {
    check(replay_batch_fixture(
              "tests/fixtures/tp-provider/419994-positive.trace", 419994)
              .empty(),
          "Ordon aggregate positive fixture");
    check(replay_batch_fixture(
              "tests/fixtures/tp-provider/419994-negative.trace", 419994)
              .empty(),
          "Ordon aggregate negative fixture");
    check(replay_batch_fixture(
              "tests/fixtures/tp-provider/420681-positive.trace", 420681) ==
              std::vector<DetectionEvent>{DetectionEvent::SumoBoComplete},
          "sumo Bo positive fixture");
    check(replay_batch_fixture(
              "tests/fixtures/tp-provider/420681-negative.trace", 420681)
              .empty(),
          "sumo Bo negative fixture");
    check(replay_batch_fixture(
              "tests/fixtures/tp-provider/420683-positive.trace", 420683) ==
              std::vector<DetectionEvent>{DetectionEvent::SumoGoronComplete},
          "sumo Goron positive fixture");
    check(replay_batch_fixture(
              "tests/fixtures/tp-provider/420683-negative.trace", 420683)
              .empty(),
          "sumo Goron negative fixture");
    check(replay_batch_fixture(
              "tests/fixtures/tp-provider/420685-positive.trace", 420685) ==
              std::vector<DetectionEvent>{DetectionEvent::BridgeBulblinComplete},
          "bridge positive fixture");
    check(replay_batch_fixture(
              "tests/fixtures/tp-provider/420685-negative.trace", 420685)
              .empty(),
          "bridge negative fixture");
    NativeSnapshot s{};
    s.gameplay = true;
    DetectorBank bank;
    bank.update(s);
    s.tp_sumo_bo = true;
    check(bank.update(s).events.empty(),
          "non-sumo carry observation is ignored");
    s.tp_sumo_present = true;
    s.tp_sumo_second = true;
    s.tp_sumo_bo = true;
    bank.update(s);
    s.tp_sumo_win = true;
    check(bank.update(s).events ==
              std::vector<DetectionEvent>{DetectionEvent::SumoBoComplete},
          "Bo sumo positive");
    s = {};
    s.gameplay = true;
    bank.reset();
    bank.update(s);
    s.tp_sumo_present = true;
    s.tp_sumo_second = true;
    s.tp_sumo_bo = false;
    bank.update(s);
    s.tp_sumo_win = true;
    check(bank.update(s).events ==
              std::vector<DetectionEvent>{DetectionEvent::SumoGoronComplete},
          "Goron sumo positive");
    s = {};
    s.gameplay = true;
    bank.reset();
    bank.update(s);
    s.tp_sumo_present = true;
    s.tp_sumo_second = true;
    s.tp_sumo_bo = true;
    s.tp_sumo_grab = true;
    s.tp_sumo_win = true;
    check(bank.update(s).events.empty(), "Bo sumo grab negative");
    s = {};
    s.gameplay = true;
    bank.reset();
    bank.update(s);
    s.tp_bridge_present = true;
    bank.update(s);
    s.tp_bridge_terminal = true;
    check(bank.update(s).events ==
              std::vector<DetectionEvent>{DetectionEvent::BridgeBulblinComplete},
          "Bridge positive");
    s.tp_bridge_terminal = false;
    s.tp_bridge_north = true;
    check(bank.update(s).events.empty(), "Bridge north negative");
  }
  {
    MilestoneState state;
    MilestoneFrame frame{};
    frame.loaded = true;
    frame.fire_terminal = true;
    check(state.update(frame).empty(), "milestones suppress load");
    frame.loaded = false;
    check(state.update(frame) ==
              std::vector<DetectionEvent>{}, "Fire load baseline");
    frame.fire_terminal = false;
    check(state.update(frame).empty(), "Fire terminal clears");
    frame.fire_terminal = true;
    check(state.update(frame) ==
              std::vector<DetectionEvent>{DetectionEvent::FireAndFlameComplete},
          "Fire and Flame positive");

    state.reset();
    frame = {};
    frame.loaded = true;
    state.update(frame);
    frame.loaded = false;
    frame.fortress_scene = true;
    frame.fortress_key_situation = true;
    frame.key_count = 1;
    state.update(frame);
    frame.fortress_key_situation = false;
    frame.key_count = 2;
    check(state.update(frame) ==
              std::vector<DetectionEvent>{DetectionEvent::FortressKeyComplete},
          "Fortress key survives actor disappearance");
    state.reset();
    frame = {};
    frame.loaded = true;
    state.update(frame);
    frame.loaded = false;
    frame.fortress_scene = true;
    frame.fortress_key_situation = true;
    frame.key_count = 1;
    state.update(frame);
    frame.fortress_key_situation = false;
    frame.fortress_alert = true;
    frame.key_count = 2;
    check(state.update(frame).empty(), "Fortress alert blocks simultaneous rise");

    state.reset();
    frame = {};
    frame.loaded = true;
    state.update(frame);
    frame.loaded = false;
    frame.flight_context = true;
    frame.glide = true;
    for (int i = 0; i < 5; ++i) {
      frame.qualifying_rupee_gets = 1;
      check(state.update(frame).empty(), "Flight rupee is not chest award");
    }
    frame.qualifying_rupee_gets = 0;
    frame.flight_chest_edge = true;
    check(state.update(frame) ==
              std::vector<DetectionEvent>{DetectionEvent::FlightByFowlComplete},
          "Flight by Fowl positive");
    state.reset();
    frame = {};
    frame.loaded = true;
    state.update(frame);
    frame.loaded = false;
    frame.flight_context = true;
    frame.glide = true;
    for (int i = 0; i < 5; ++i) {
      frame.qualifying_rupee_gets = 1;
      state.update(frame);
    }
    frame.qualifying_rupee_gets = 0;
    frame.glide = false;
    frame.flight_context = false;
    state.update(frame);
    frame.flight_context = true;
    frame.flight_chest_edge = true;
    check(state.update(frame).empty(),
          "Flight context reset blocks stale chest award");

    state.reset();
    frame = {};
    frame.loaded = true;
    state.update(frame);
    frame.loaded = false;
    frame.iza_first_offence = true;
    state.update(frame);
    frame.iza_first_offence = false;
    frame.iza_demand = true;
    frame.iza_gameplay = true;
    state.update(frame);
    frame.iza_demand = false;
    check(state.update(frame) ==
              std::vector<DetectionEvent>{DetectionEvent::IzaPaidComplete},
          "Iza refusal then payment");
    state.reset();
    frame = {};
    frame.loaded = true;
    frame.iza_first_offence = true;
    frame.iza_demand = true;
    state.update(frame);
    frame.loaded = false;
    frame.iza_first_offence = true;
    frame.iza_demand = false;
    check(state.update(frame).empty(), "Iza immediate payment negative");
  }
  final_mapping_tests();
  check_validation_traces();
  return 0;
}
