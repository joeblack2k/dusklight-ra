#pragma once

#include <bitset>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <initializer_list>

class fopAc_ac_c;

namespace dusk::ra::tp {

constexpr unsigned area_flag_tbox_id(std::uint16_t event_flag) {
  const auto byte = static_cast<unsigned>(event_flag >> 8);
  const auto mask = static_cast<unsigned>(event_flag & 0xff);
  unsigned bit = 0;
  while (((mask >> bit) & 1u) == 0)
    ++bit;
  const auto bits_to_skip = 8u * (3u - (byte % 4u));
  return ((byte / 4u) << 5u) | ((bit + bits_to_skip) & 31u);
}

static_assert(area_flag_tbox_id(0x0020) == 29);
static_assert(area_flag_tbox_id(0x0708) == 35);

constexpr std::uint32_t kBalloonScoreTarget = 61454;
constexpr std::uint32_t kGoatHerdingTimeTargetMs = 60000;
constexpr std::uint8_t kRapidRideScoreTarget = 25;

enum class PersistentState : std::uint8_t {
  Slingshot,
  AllBottles,
  FaronLight,
  ForestFusedShadow,
  EldinLight,
  GoronFusedShadow,
  LanayruLight,
  LakebedFusedShadow,
  ArbiterMirrorShard,
  SnowpeakMirrorShard,
  TimeMirrorShard,
  SkyMirrorShard,
  AllHiddenSkills,
  AllHearts,
  AllBombBags,
  MagicArmor,
  AllFish,
  MasterSword,
  ReturnedToZelda,
  ShadMysterySolved,
  AllBugsDelivered,
  JovaniCured,
  HylianShield,
  Hawkeye,
  StarGameTwo,
  MaloMartTakeover,
  ThreeHeartGoronMines,
  ThreeHeartLakebedTemple,
  ThreeHeartArbitersGrounds,
  ThreeHeartSnowpeakRuins,
  ThreeHeartTempleOfTime,
  ThreeHeartCityInTheSky,
  CoralEarring,
  IliaMemoryRestored,
  CityInTheSkyEntered,
  PalaceOfTwilightCleared,
  RollgoalEight,
  YetaHeartPiece,
  ThreeHeartPalaceOfTwilight,
  TalkedToEpona,
  ColinRescued,
  KittyGameCleared,
  FirstZeldaMeeting,
  ReekfishTrailComplete,
  CaveFloor10,
  CaveFloor20,
  CaveFloor30,
  CaveFloor40,
  CaveFloor50,
  CaveFloor50Restricted,
  SinkingLure,
  GoatsStoppedTwice,
  HanchStung,
  JaggleAnnoyed,
  HyruleCastleTreasureRoom = 54,
  GoronMinesTreasure = 55,
  ForestTempleTreasure = 56,
  LakebedTempleTreasure = 57,
  ArbitersGroundsTreasure = 58,
  SnowpeakRuinsTreasure = 59,
  TempleOfTimeTreasure = 60,
  CityInTheSkyTreasure = 61,
  PalaceOfTwilightTreasure = 62,
  HyruleCastleTreasure = 63,
  DoingAnythingForMoney = 64,
  VillageSecrets = 65,
  HyliaTreasure = 66,
  HeroOfPuppies = 67,
  MatterMcFlyChicken = 68,
  GrottoPots = 69,
  HenaFishingFlags = 70,
  TempleOfTreasures = 71,
  OrdonAggregate = 72,
  Count,
};

constexpr std::size_t kPersistentStateCapacity = 128;
using PersistentStates = std::bitset<kPersistentStateCapacity>;
static_assert(static_cast<std::size_t>(PersistentState::Count) <=
              kPersistentStateCapacity);

inline bool has_persistent_state(const PersistentStates& states,
                                 PersistentState state) {
  return states.test(static_cast<std::size_t>(state));
}

bool doing_anything_for_money(bool ordon_item, bool boomerang_owned) noexcept;
bool all_persistent_flags(const std::vector<bool>& flags) noexcept;

bool created_player_bomb(void* retval) noexcept;
bool genuine_puppet_death(std::int16_t action, std::int16_t health) noexcept;
bool puppet_zelda_terminal(std::int16_t action, std::int16_t mode,
                           std::int16_t health) noexcept;
bool fortress_bulblin_terminal(std::int16_t action,
                               std::int16_t health) noexcept;
bool aeralfos_terminal(std::uint8_t type, std::uint8_t action,
                       std::uint8_t subaction,
                       std::int16_t health) noexcept;

enum class DetectionEvent {
  EponaTamed,
  HaloComplete,
  PuppyFetchComplete,
  BalloonScoreReached,
  GoatHerdingUnderOneMinute,
  RapidRideScoreReached,
  SkullfishCaught,
  BombfishCaught,
  RupeeBagCaught,
  EmptyCanCaught,
  TwigCaught,
  WheelCaught,
  RecordBassCaught,
  RecordLoachCaught,
  RecordPikeCaught,
  RecordCatfishCaught,
  LoachReleased,
  LureHeartCaught,
  PuppyCarried,
  CuccoControlled,
  BarnesWaterDrop,
  GoldenCuccoMessage,
  HenaEjection,
  SecondBootCaught,
  GanondorfFinished,
  ArmogohmaEyeSmash,
  GanondorfFishingDistraction,
  HeartOfGold,
  PowerOfGold,
  GanondorfDuelBegin,
  GanondorfDuelFail,
  GanondorfDuelComplete,
  TrillNestegg,
  TrillOneRupee,
  TrillPeace,
  PumpkinRegrown,
  LostPostComplete,
  DiababaComplete,
  FyrusComplete,
  MorpheelComplete,
  ArgorokComplete,
  BeastGanonComplete,
  OokComplete,
  DangoroComplete,
  DekuToadComplete,
  DeathSwordComplete,
  BlizzetaComplete,
  BossAttemptFail,
  StallordCleanComplete,
  DarkhammerCleanComplete,
  TempleOfTimeDarknutComplete,
  ArmogohmaCleanComplete,
  PhantomZantCleanComplete,
  ZantAllFormsComplete,
  ZantMortalDrawComplete,
  TrillGuestDismissed,
  RollingGoronsComplete,
  WagonCleanComplete,
  PuppetHundredComplete,
  StonePuzzleTwelveComplete,
  SkullKidFirstTimedComplete,
  SkullKidSecondTimedComplete,
  HyruleCastleBulblinBootsComplete,
  PuppetZeldaBottleComplete,
  DarkRiderTimedComplete,
  FyrusThreeArrowsComplete,
  FortressBulblinCleanComplete,
  AeralfosCleanComplete,
  TempleOfTreasuresComplete,
  PrettyGoodComplete,
  PrettyGoodFail,
  MorpheelSwitchComplete,
  CuccosComplete,
  SumoBoComplete,
  SumoGoronComplete,
  BridgeBulblinComplete,
  FireAndFlameComplete,
  FortressKeyComplete,
  FlightByFowlComplete,
  IzaPaidComplete,
  GhostRatsComplete,
  TimedBulblinComplete,
  BridgeDuelComplete,
  BridgeDuelFail,
};

enum class FishingCatch : std::uint8_t {
  None,
  Skullfish,
  Bombfish,
  RupeeBag,
  EmptyCan,
  Twig,
  Wheel,
  Boot,
};

enum class FishingKind : std::uint8_t {
  None,
  Bass,
  Loach,
  Pike,
  Catfish,
};

enum class BarnesWaterState : std::uint8_t {
  Absent,
  Active,
  Complete,
};

struct NativeSnapshot {
  bool gameplay = false;
  bool save_loaded = false;
  bool slingshot_owned = false;
  std::uint8_t bottle_count = 0;
  std::uint32_t balloon_score = 0;
  bool ganondorf_duel = false;
  bool ganondorf_finish = false;
  std::uint8_t armogohma_hit_count = 0;
  bool armogohma_eye_smash = false;
  bool ganondorf_fishing_distraction = false;
  bool paused = false;
  std::uint64_t monotonic_ms = 0;
  std::uint16_t life = 0;
  std::uint16_t max_life = 0;
  bool magic_armor_owned = false;
  bool magic_armor_equipped = false;
  std::uint16_t rupees = 0;
  PersistentStates persistent_states;
  bool goat_herding = false;
  std::uint8_t meter_count = 0;
  std::uint8_t meter_max = 0;
  std::uint32_t goat_time_ms = 0;
  bool canoe_riding = false;
  FishingCatch fishing_catch = FishingCatch::None;
  bool hena_present = false;
  bool fish_catch_flow = false;
  FishingKind fish_kind = FishingKind::None;
  bool fish_record = false;
  bool fish_release_selected = false;
  bool lure_heart = false;
  bool puppy_carrying = false;
  bool cucco_playing = false;
  BarnesWaterState barnes_water = BarnesWaterState::Absent;
  bool golden_cucco_message = false;
  bool hena_ejection = false;
  struct BossFrame {
    bool loaded = false;
    bool diababa = false;
    std::int16_t action = 0;
    std::int16_t mode = 0;
    float anim_frame = 0.0f;
    bool fyrus = false;
    bool heavy_boots = false;
    bool morpheel = false;
    std::int32_t anim_id = 0;
    bool argorok = false;
    bool argorok_dead = false;
    bool magic_armor = false;
    bool beast_ganon = false;
    bool beast_ganon_dead = false;
    bool now_wolf = false;
    bool wolf = false;
    bool damage = false;
    bool ook = false;
    std::int16_t ook_action = 0;
    std::int32_t boomerang_id = 0;
    bool dangoro = false;
    std::int16_t dangoro_action = 0;
    bool deku_toad = false;
    std::uint8_t deku_dead = 0;
    bool death_sword = false;
    std::int32_t death_sword_action = 0;
    bool blizzeta = false;
    std::int32_t blizzeta_action = 0;
    bool clawshot_launch = false;
    bool player_bomb = false;
    unsigned iron_ball_throws = 0;
    unsigned arrow_shots = 0;
  } boss;
  struct AdvancedBossFrame {
    bool loaded = false;
    bool stallord = false;
    std::uint8_t stallord_arg0 = 0;
    std::uint16_t stallord_action = 0;
    std::uint8_t stallord_phase = 0;
    bool stallord_dead = false;
    bool darkhammer = false;
    std::uint16_t darkhammer_action = 0;
    bool darknut_temple = false;
    std::uint16_t darknut_action_mode1 = 0;
    std::uint8_t darknut_type = 0;
    bool armogohma = false;
    bool armogohma_disappear = false;
    bool phantom_zant = false;
    std::uint16_t phantom_zant_action = 0;
    bool damage = false;
    bool magic_armor = false;
    bool clawshot_launch = false;
    bool sword_cut = false;
    bool mortal_draw = false;
    bool iron_boots = false;
  } advanced_boss;
  struct ZantFrame {
    bool loaded = false;
    bool present = false;
    std::uint8_t phase = 0;
    std::uint16_t action = 0;
    bool damage = false;
    bool magic_armor = false;
    bool sword_cut = false;
    bool mortal_draw = false;
    bool iron_boots = false;
  } zant;
  bool tp_morpheel_switch = false;
  bool tp_morpheel_present = false;
  bool tp_morpheel_active = false;
  bool tp_morpheel_action_zero = false;
  bool tp_raca_present = false;
  bool tp_raca_type_zero = false;
  bool tp_raca_bit72 = false;
  bool tp_sp128 = false;
  bool tp_sp128_switch_e0 = false;
  unsigned tp_sp128_enemy_count = 0;
  bool tp_sp128_enemy_failed = false;
  bool tp_sumo_present = false;
  bool tp_sumo_bo = false;
  bool tp_sumo_second = false;
  bool tp_sumo_grab = false;
  bool tp_sumo_win = false;
  bool tp_bridge_present = false;
  bool tp_bridge_north = false;
  bool tp_bridge_terminal = false;
  std::uint8_t lost_post_events = 0;
};

struct DetectionFrame {
  bool save_loaded = false;
  PersistentStates persistent_states;
  bool ganondorf_attempt_active = false;
  std::vector<DetectionEvent> events;
};

struct MilestoneFrame {
  bool loaded = false;
  bool fire_terminal = false;
  bool fortress_key_situation = false;
  bool fortress_scene = false;
  unsigned key_count = 0;
  bool fortress_alert = false;
  bool glide = false;
  bool flight_context = false;
  unsigned qualifying_rupee_gets = 0;
  bool flight_chest_edge = false;
  bool iza_first_offence = false;
  bool iza_demand = false;
  bool iza_gameplay = false;
};

class MilestoneState {
 public:
  std::vector<DetectionEvent> update(const MilestoneFrame&);
  void reset() noexcept;

 private:
  bool loaded_ = false;
  bool fire_seen_ = false;
  bool fortress_armed_ = false;
  unsigned fortress_key_ = 0;
  bool flight_armed_ = false;
  unsigned flight_rupees_ = 0;
  bool flight_chest_ = false;
  bool iza_offence_ = false;
  bool iza_demand_previous_ = false;
  bool iza_demand_active_ = false;
  bool iza_refused_ = false;
  bool iza_gameplay_after_demand_ = false;
};

struct SpecialFrame {
  bool loaded = false;
  bool horse_run = false;
  bool epona_rescued = false;
  bool horse_throw_off = false;
  const char* stage = nullptr;
  bool bow_game_attempting = false;
  bool hawkeye_used = false;
  unsigned bow_arrow_shots = 0;
  bool bow_target_hit = false;
  bool bow_game_complete = false;
  bool puppy_food_complete = false;
  std::uint32_t puppy_key = 0;
};

struct FinalMappingFrame {
  bool loaded = false;
  bool active = false;
  bool ghosts_all = false;
  std::vector<std::uint8_t> ghost_edges;
  bool timed_scene = false;
  bool bridge_scene = false;
  bool timed_rider = false;
  std::int16_t timed_rider_action = 0;
  std::int16_t timed_leader_action = 0;
  std::int8_t timed_leader_demo_mode = 0;
  std::int8_t timed_leader_lap = 0;
  bool bridge_rider = false;
  std::int16_t bridge_rider_action = 0;
  std::int16_t bridge_leader_action = 0;
  std::int8_t bridge_leader_lap = 0;
  bool bridge_on_horse = false;
  bool event_running = false;
  bool boar_force_get_off = false;
  std::uint64_t monotonic_ms = 0;
};

class FinalMappingState {
 public:
  std::vector<DetectionEvent> update(const FinalMappingFrame&);
  void reset() noexcept;

 private:
  bool loaded_ = false;
  bool timed_active_ = false;
  bool timed_terminal_ = false;
  bool timed_blocked_ = false;
  std::uint64_t timed_start_ms_ = 0;
  bool bridge_active_ = false;
  bool bridge_terminal_ = false;
  bool bridge_failed_ = false;
  bool bridge_blocked_ = false;
  std::bitset<22> ghost_keys_;
  bool ghost_terminal_ = false;
};

class SpecialMappingState {
 public:
  std::vector<DetectionEvent> update(const SpecialFrame&);
  void reset() noexcept;

 private:
  bool loaded_ = false;
  bool horse_active_ = false;
  bool horse_failed_ = false;
  bool horse_rescued_ = false;
  bool halo_active_ = false;
  unsigned halo_shots_ = 0;
  bool halo_failed_ = false;
  std::uint8_t puppies_ = 0;
  bool puppy_terminal_[2] = {};
  bool halo_complete_seen_ = false;
};

struct TrillTransaction {
  int payment_diff = 0;
  int price_diff = 0;
};

struct PumpkinObservation {
  const void* actor = nullptr;
  unsigned type = 0;
  float scale = 0.0f;
  bool loaded = false;
};

struct ActorStateObservation {
  std::uint32_t id = 0;
  std::uint8_t state = 0;
};

struct ChallengeFrame {
  bool loaded = false;
  bool trill_present = false;
  bool trill_angry = false;
  bool trill_field_active = false;
  bool trill_return_path = false;
  bool goron_scene = false;
  bool goron_actor_present = false;
  std::vector<std::uint32_t> goron_toss_ids;
  bool coach_scene = false;
  bool coach_present = false;
  bool coach_route_active = false;
  bool coach_terminal_switch = false;
  unsigned coach_fire_count = 0;
  unsigned coach_damage = 0;
  bool coach_switch_37 = false;
  bool game_over = false;
  bool skull_scene = false;
  bool skull_present = false;
  std::uint8_t skull_stage = 0;
  std::uint8_t skull_action = 0;
  bool skull_puppet_delete = false;
  bool skull_second_encounter = false;
  std::vector<std::uint32_t> puppet_death_ids;
  bool stone_scene = false;
  bool stone_goal = false;
  std::vector<ActorStateObservation> statues;
  bool paused = false;
  std::uint64_t monotonic_ms = 0;
};

struct V019Frame {
  bool loaded = false;
  bool damage = false;
  bool magic_armor = false;
  bool iron_boots = false;
  bool sword_cut = false;
  bool other_attack = false;
  unsigned arrow_shots = 0;
  bool paused = false;
  std::uint64_t monotonic_ms = 0;

  bool castle_bulblin = false;
  std::int16_t castle_action = 0;
  std::int8_t castle_actor_set = 0;

  bool puppet_zelda = false;
  std::int16_t puppet_action = 0;
  std::int16_t puppet_mode = 0;
  std::int16_t puppet_health = 0;
  std::uint8_t puppet_bottle_timer = 0;
  std::uint8_t puppet_sword_timer = 0;

  bool dark_rider = false;
  std::int16_t dark_rider_action = 0;
  std::int16_t dark_rider_move = 0;
  bool dark_rider_horse = false;

  bool fyrus = false;
  std::int16_t fyrus_action = 0;
  std::int16_t fyrus_mode = 0;

  bool fortress_bulblin = false;
  std::int16_t fortress_action = 0;
  std::int16_t fortress_health = 0;
  std::int8_t fortress_actor_set = 0;

  bool aeralfos = false;
  std::uint8_t aeralfos_action = 0;
  std::uint8_t aeralfos_subaction = 0;
  std::uint8_t aeralfos_mode = 0;
  std::uint8_t aeralfos_type = 0xff;
  std::int16_t aeralfos_health = 0;
};

class TpMilestoneState {
 public:
  void reset() noexcept;
  std::vector<DetectionEvent> update_trill(const TrillTransaction&);
  std::vector<DetectionEvent> update_trill_attack(
      bool actor_present, bool attack, int payment_diff, bool loaded);
  std::vector<DetectionEvent> update_pumpkin(const PumpkinObservation&);

 private:
  bool trill_attack_ = false;
  bool trill_attack_armed_ = false;
  bool trill_peace_paid_ = false;
  const void* pumpkin_actor_ = nullptr;
  bool pumpkin_zero_ = false;
};

struct LostPostObservation {
  std::uint8_t completed = 0;
  bool loaded = false;
};

class LostPostState {
 public:
  std::vector<DetectionEvent> update(const LostPostObservation&) noexcept;
  void reset() noexcept;

 private:
  std::uint8_t completed_ = 0;
};

class DetectorBank {
 public:
  DetectionFrame update(const NativeSnapshot& snapshot);
  void reset() noexcept;

 private:
  bool gameplay_ = false;
  bool finish_ = false;
  bool armogohma_eye_smash_ = false;
  bool fishing_state_ = false;
  bool paused_ = false;
  bool fishing_distraction_ = false;
  std::uint64_t fishing_ms_ = 0;
  std::uint64_t last_monotonic_ms_ = 0;
  bool monotonic_seen_ = false;
  bool duel_ = false;
  bool attempt_active_ = false;
  bool attempt_failed_ = false;
  std::uint16_t life_ = 0;
  std::uint32_t balloon_score_ = 0;
  bool goat_herding_complete_ = false;
  bool canoe_riding_ = false;
  FishingCatch fishing_catch_ = FishingCatch::None;
  bool fish_catch_flow_ = false;
  FishingKind fish_kind_ = FishingKind::None;
  bool fish_hena_ = false;
  bool fish_record_ = false;
  bool fish_release_selected_ = false;
  bool lure_heart_ = false;
  bool puppy_carrying_ = false;
  bool cucco_playing_ = false;
  bool barnes_water_armed_ = false;
  bool golden_cucco_message_ = false;
  bool hena_ejection_ = false;
  bool tp_sp128_active_ = false;
  bool tp_sp128_failed_ = false;
  bool tp_sp128_switch_ = false;
  bool tp_morpheel_present_ = false;
  bool tp_morpheel_switch_ = false;
  bool tp_raca_present_ = false;
  bool tp_raca_bit_ = false;
  bool tp_sumo_active_ = false;
  bool tp_sumo_failed_ = false;
  bool tp_sumo_bo_ = false;
  bool tp_bridge_active_ = false;
  bool tp_bridge_failed_ = false;
  bool tp_bridge_terminal_ = false;
  bool loach_pending_release_ = false;
  // ponytail: session-local count; durable boot history is unavailable here.
  unsigned boot_catch_count_ = 0;
};

class BossAttemptBank {
 public:
  std::vector<DetectionEvent> update(const NativeSnapshot::BossFrame&);
  void reset() noexcept;

 private:
  struct Attempt {
    bool active = false;
    bool failed = false;
    bool present = false;
    bool terminal = false;
  };
  std::array<Attempt, 10> attempts_{};
  bool loaded_ = false;
  std::array<std::int32_t, 10> last_edges_{};
  bool last_dangoro_grab_ = false;
  bool last_iron_ball_throw_ = false;
  std::array<unsigned, 10> counts_{};
};

class AdvancedBossAttemptBank {
 public:
  std::vector<DetectionEvent> update(
      const NativeSnapshot::AdvancedBossFrame&);
  void reset() noexcept;

 private:
  struct Attempt {
    bool present = false;
    bool active = false;
    bool failed = false;
    bool terminal = false;
    bool mortal_draw_seen = false;
  };
  std::array<Attempt, 5> attempts_{};
  bool loaded_ = false;
  bool last_armogohma_disappear_ = false;
};

class ZantAttemptBank {
 public:
  explicit ZantAttemptBank(bool mortal_draw_only = false)
      : mortal_draw_only_(mortal_draw_only) {}
  std::vector<DetectionEvent> update(const NativeSnapshot::ZantFrame&);
  void reset() noexcept;

 private:
  bool loaded_ = false;
  bool present_ = false;
  bool active_ = false;
  bool failed_ = false;
  bool terminal_ = false;
  std::uint8_t last_phase_ = 0;
  std::uint8_t phase_mask_ = 0;
  bool mortal_draw_seen_ = false;
  bool mortal_draw_only_ = false;
};

class ChallengeAttemptBank {
 public:
  std::vector<DetectionEvent> update(const ChallengeFrame&);
  void reset() noexcept;

 private:
  struct TimerAttempt {
    bool active = false;
    bool terminal = false;
    std::uint64_t elapsed_ms = 0;
    std::uint64_t last_ms = 0;
    bool paused = false;
  };
  bool loaded_ = false;
  bool trill_angry_ = false;
  bool trill_armed_ = false;
  std::vector<std::uint32_t> goron_ids_;
  bool coach_present_ = false;
  bool coach_route_active_ = false;
  bool coach_active_ = false;
  bool coach_failed_ = false;
  bool coach_terminal_ = false;
  bool skull_present_ = false;
  bool skull_active_ = false;
  bool puppet_active_ = false;
  std::vector<std::uint32_t> puppet_ids_;
  bool stone_active_ = false;
  bool stone_goal_ = false;
  unsigned stone_moves_ = 0;
  std::vector<ActorStateObservation> statue_states_;
  std::array<TimerAttempt, 2> timers_{};
};

class V019AttemptBank {
 public:
  std::vector<DetectionEvent> update(const V019Frame&);
  void reset() noexcept;

 private:
  struct Attempt {
    bool present = false;
    bool active = false;
    bool failed = false;
    bool terminal = false;
    bool required_seen = false;
    unsigned count = 0;
  };
  struct TimedAttempt {
    bool present = false;
    bool phase = false;
    bool active = false;
    bool terminal = false;
    bool paused = false;
    std::uint64_t elapsed_ms = 0;
    std::uint64_t last_ms = 0;
  };
  bool loaded_ = false;
  Attempt castle_;
  Attempt puppet_;
  TimedAttempt rider_;
  Attempt fyrus_;
  Attempt fortress_;
  Attempt aeralfos_;
};

}  // namespace dusk::ra::tp
