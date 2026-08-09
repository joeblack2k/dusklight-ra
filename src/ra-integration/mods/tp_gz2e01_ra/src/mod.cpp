#include "detectors.hpp"
#include "provider_core.hpp"
#include "../../ra_core/src/sha256.hpp"

#include "global.h"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_arrow.h"
#include "d/actor/d_a_b_gg.h"
#include "d/actor/d_a_b_gnd.h"
#include "d/actor/d_a_b_ds.h"
#include "d/actor/d_a_b_tn.h"
#include "d/actor/d_a_b_gm.h"
#include "d/actor/d_a_b_zant.h"
#include "d/actor/d_a_b_bq.h"
#include "d/actor/d_a_b_ob.h"
#include "d/actor/d_a_b_dr.h"
#include "d/actor/d_a_e_fm.h"
#include "d/actor/d_a_e_hzelda.h"
#include "d/actor/d_a_e_rd.h"
#include "d/actor/d_a_e_wb.h"
#include "d/actor/d_a_npc_raca.h"
#include "d/actor/d_a_npc_post.h"
#include "d/actor/d_a_npc_wrestler.h"
#include "d/d_save.h"
#include "d/actor/d_a_e_th.h"
#include "d/actor/d_a_e_pz.h"
#include "d/actor/d_a_e_mk.h"
#include "d/actor/d_a_e_mk_bo.h"
#include "d/actor/d_a_npc_hoz.h"
#include "d/actor/d_a_tbox.h"
#include "d/actor/d_a_e_gob.h"
#include "d/actor/d_a_e_dt.h"
#include "d/actor/d_a_e_gs.h"
#include "d/actor/d_a_e_vt.h"
#include "d/actor/d_a_b_yo.h"
#include "d/d_bomb.h"
#include "d/actor/d_a_b_mgn.h"
#include "d/actor/d_a_do.h"
#include "d/actor/d_a_mg_rod.h"
#include "d/actor/d_a_ni.h"
#include "d/actor/d_a_myna.h"
#include "d/actor/d_a_npc_bans.h"
#include "d/actor/d_a_npc_henna.h"
#include "d/actor/d_a_obj_pumpkin.h"
#include "d/actor/d_a_obj_gra2.h"
#include "d/actor/d_a_npc_coach.h"
#include "d/actor/d_a_e_pm.h"
#include "d/actor/d_a_e_fs.h"
#include "d/actor/d_a_obj_sekizoa.h"
#include "d/actor/d_a_npc.h"
#include "d/d_com_inf_game.h"
#include "d/d_event.h"
#include "d/d_path.h"
#include "d/d_item_data.h"
#include "d/d_item.h"
#include "d/d_meter2_info.h"
#include "d/d_msg_object.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"
#include "mods/service.hpp"
#if defined(__has_include) && __has_include(<mods/meta.hpp>)
#include "mods/svc/hook.hpp"
#else
#include "mods/hook.hpp"
#endif
#include "ra/award_service.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <utility>

#if defined(__has_include) && __has_include(<mods/meta.hpp>)
// The pre-metadata SDK exposed hook helpers in dusk::mods; current SDKs use mods.
namespace dusk {
namespace mods = ::mods;
}
#endif

using EventResetHookTarget = void (dEvt_control_c::*)();

#if defined(__has_include) && __has_include(<mods/meta.hpp>)
DEFINE_HOOK(&daMyna_c::byebye_talk_init, RaTrillTransactionHook);
DEFINE_HOOK(static_cast<EventResetHookTarget>(&dEvt_control_c::reset), RaEventResetHook);
DEFINE_HOOK(&daMyna_c::attack_fly2_move, RaTrillAttackHook);
DEFINE_HOOK(&daObj_GrA_c::checkThrow, RaGoronThrowHook);
DEFINE_HOOK(&daAlink_c::setDamagePoint, RaLinkDamageHook);
DEFINE_HOOK(&daObj_Pumpkin_c::crash, RaPumpkinCrashHook);
DEFINE_HOOK(&dBomb_c::createNormalBombPlayer, RaNormalBombHook);
DEFINE_HOOK(&dBomb_c::createWaterBombPlayer, RaWaterBombHook);
DEFINE_HOOK(&dBomb_c::createInsectBombPlayer, RaInsectBombHook);
DEFINE_HOOK(&daAlink_c::setHookshotPos, RaHookshotPosHook);
DEFINE_HOOK(&daAlink_c::checkUpperItemActionBow, RaBowActionHook);
DEFINE_HOOK(&daAlink_c::boarForceGetOff, RaBoarForceGetOffHook);
DEFINE_HOOK(&execItemGet, RaFlightItemGetHook);
#define RA_HOOK_PRE(target, entry, hooks, callback) dusk::mods::hook::add_pre<entry>(hooks, callback)
#define RA_HOOK_POST(target, entry, hooks, callback) dusk::mods::hook::add_post<entry>(hooks, callback)
#else
#define RA_HOOK_PRE(target, entry, hooks, callback) dusk::mods::hook_add_pre<target>(hooks, callback)
#define RA_HOOK_POST(target, entry, hooks, callback) dusk::mods::hook_add_post<target>(hooks, callback)
#endif

DEFINE_MOD();
IMPORT_SERVICE_VERSION(RaAwardService, svc_ra, 2);
IMPORT_SERVICE(HookService, svc_hook);

namespace {

template <typename T>
T actor_field(const void* actor, std::size_t offset) {
  T value{};
  std::memcpy(&value, static_cast<const std::uint8_t*>(actor) + offset,
              sizeof(value));
  return value;
}

// Fixed RA identity for USA GZ2E01; no disc hash is computed at runtime.
constexpr char kGameHash[] = "0d02d0c796d09d6df9109ffba0dca877";
constexpr char kProviderVersion[] = "tp-gz2e01-ra/0.26.0";
// d_a_b_gm.cpp: enum action values WAIT=0, MOVE=1, BEAM=5,
// KOGOMA=6, DAMAGE=10, DROP=11.
constexpr std::int16_t kArmogohmaActionDrop = 11;
struct MappingSpec {
  std::uint32_t achievement_id;
  const char* revision;
  const char* detector_id;
  const char* evidence;
  int state_bit;
  bool live_ready;
};

#include "mapping_registry.inc"

using MappingIndex = std::size_t;
constexpr std::size_t kMappingCount = kMappingSpecs.size();
std::array<RaMappingDefinition, kMappingCount> mappings{};
std::array<const char*, kMappingCount> mapping_revisions{};
std::array<std::uint32_t, kMappingCount> mapping_flags{};

struct PendingFact {
  dusk::ra::tp::Fact fact;
  std::uint64_t occurred_at_unix_ms = 0;
  std::uint64_t sequence = 0;
};

struct MappingRuntime {
  std::unique_ptr<dusk::ra::tp::ProviderCore> core;
  std::optional<PendingFact> pending;
  std::uint64_t event_sequence = 1;
  std::uint32_t retry_frames = 0;
  bool submitted = false;
};

std::array<MappingRuntime, kMappingCount> runtimes;
dusk::ra::tp::DetectorBank detectors;
dusk::ra::tp::BossAttemptBank boss_attempts;
dusk::ra::tp::AdvancedBossAttemptBank advanced_boss_attempts;
dusk::ra::tp::ZantAttemptBank zant_attempts;
dusk::ra::tp::ZantAttemptBank zant_mortal_draw_attempts{true};
dusk::ra::tp::ChallengeAttemptBank challenge_attempts;
dusk::ra::tp::V019AttemptBank v019_attempts;
dusk::ra::tp::MilestoneState milestone_achievements;
dusk::ra::tp::SpecialMappingState special_mappings;
dusk::ra::tp::FinalMappingState final_mappings;
std::uint64_t provider_handle = RA_AWARD_INVALID_HANDLE;
std::uint64_t provider_generation = 0;
std::uint64_t submission_sequence = 1;
bool observing = false;
dusk::ra::tp::TpMilestoneState milestone_state;
dusk::ra::tp::LostPostState lost_post_state;
std::uint32_t pending_hook_events = 0;
std::uint8_t pending_lost_post_events = 0;
bool pending_damage = false;
bool pending_player_bomb = false;
bool pending_clawshot_launch = false;
bool hookshot_shoot_before = false;
fpc_ProcID bow_arrow_before = fpcM_ERROR_PROCESS_ID_e;
unsigned pending_arrow_shots = 0;
bool pending_boar_throw_off = false;
bool pending_bridge_force_get_off = false;
std::uint8_t previous_arrows = 0;
// ponytail: one tracked crash is enough; use a fixed ID array if concurrent
// pumpkin regrowth becomes observable in normal play.
fpc_ProcID pumpkin_actor_id = fpcM_ERROR_PROCESS_ID_e;
std::vector<std::uint32_t> pending_goron_toss_ids;
bool pending_trill_return = false;
unsigned pending_flight_rupee_gets = 0;
bool last_flight_chest_saved = false;

constexpr std::uint32_t hook_event_bit(
    dusk::ra::tp::DetectionEvent event) {
  using dusk::ra::tp::DetectionEvent;
  switch (event) {
    case DetectionEvent::TrillNestegg:
      return 1u << 0;
    case DetectionEvent::TrillOneRupee:
      return 1u << 1;
    case DetectionEvent::TrillPeace:
      return 1u << 2;
    case DetectionEvent::PumpkinRegrown:
      return 1u << 3;
    default:
      return 0;
  }
}

void queue_hook_events(
    const std::vector<dusk::ra::tp::DetectionEvent>& events) {
  for (const auto event : events)
    pending_hook_events |= hook_event_bit(event);
}

std::uint8_t lost_post_key(const char* stage, int room, std::uint32_t flow) {
  struct Key { const char* stage; int room; std::uint32_t flow; };
  static constexpr Key keys[] = {
      {"R_SP116", 5, 1106}, {"R_SP109", 2, 58}, {"F_SP00", 0, 45},
      {"D_SB01", 49, 57}, {"F_SP113", 0, 25}, {"F_SP112", 1, 0}};
  for (std::uint8_t i = 0; i < 6; ++i)
    if (std::strcmp(stage, keys[i].stage) == 0 && room == keys[i].room &&
        flow == keys[i].flow)
      return static_cast<std::uint8_t>(1u << i);
  return 0;
}

HookAction on_event_reset_pre(ModContext*, void* args, void*, void*) {
  if (!observing)
    return HOOK_CONTINUE;
  auto* event = dusk::mods::arg<dEvt_control_c*>(args, 0);
  if (event == nullptr)
    return HOOK_CONTINUE;
  auto* pt1 = event->getPt1();
  if (pt1 == nullptr || fopAcM_GetName(pt1) != fpcNm_NPC_POST_e ||
      !pt1->eventInfo.checkCommandTalk())
    return HOOK_CONTINUE;
  auto* post = static_cast<daNpc_Post_c*>(pt1);
  if (post->getType() == 2)
    pending_lost_post_events |= lost_post_key(
        dComIfGp_getStartStageName(), fopAcM_GetRoomNo(pt1),
        post->getFlowNodeNo());
  return HOOK_CONTINUE;
}

HookAction on_trill_transaction(
    ModContext*, void* args, void*, void*) {
  if (!observing)
    return HOOK_CONTINUE;
  auto* trill = dusk::mods::arg<daMyna_c*>(args, 0);
  if (trill != nullptr) {
    queue_hook_events(milestone_state.update_trill(
        {dMsgObject_getTotalPayment() - trill->field_0x922,
         dMsgObject_getTotalPrice() - trill->field_0x920}));
  }
  return HOOK_CONTINUE;
}

void observe_trill_attack(daMyna_c* trill, bool loaded) {
  const bool present = trill != nullptr;
  const bool attack =
      present && dComIfGs_isEventBit(
                     u16(dSv_event_flag_c::saveBitLabels[802]));
  const int payment_diff =
      present ? dMsgObject_getTotalPayment() - trill->field_0x922 : 0;
  queue_hook_events(milestone_state.update_trill_attack(
      present, attack, payment_diff, loaded));
}

void on_trill_attack_return(
    ModContext*, void* args, void*, void*) {
  if (!observing)
    return;
  auto* trill = dusk::mods::arg<daMyna_c*>(args, 0);
  observe_trill_attack(trill, false);
  pending_trill_return =
      trill != nullptr && trill->field_0x937 == 0 &&
      !dComIfGs_isEventBit(u16(dSv_event_flag_c::saveBitLabels[802]));
}

void on_goron_throw_return(
    ModContext*, void* args, void* retval, void*) {
  bool thrown = false;
  if (retval != nullptr)
    std::memcpy(&thrown, retval, sizeof(thrown));
  auto* goron = dusk::mods::arg<daObj_GrA_c*>(args, 0);
  if (observing && thrown && goron != nullptr &&
      std::strcmp(dComIfGp_getStartStageName(), "F_SP109") == 0 &&
      actor_field<std::uint8_t>(goron, 0x0A7E) == 1)
    pending_goron_toss_ids.push_back(
        static_cast<std::uint32_t>(fopAcM_GetID(goron)));
}

void on_pumpkin_crash(
    ModContext*, void* args, void*, void*) {
  if (!observing)
    return;
  auto* pumpkin = dusk::mods::arg<daObj_Pumpkin_c*>(args, 0);
  if (pumpkin != nullptr)
    pumpkin_actor_id = fopAcM_GetID(pumpkin);
}

void append_hook_events(dusk::ra::tp::DetectionFrame& frame) {
  using dusk::ra::tp::DetectionEvent;
  for (const auto event :
       {DetectionEvent::TrillNestegg, DetectionEvent::TrillOneRupee,
        DetectionEvent::TrillPeace, DetectionEvent::PumpkinRegrown}) {
    if ((pending_hook_events & hook_event_bit(event)) != 0)
      frame.events.push_back(event);
  }
  pending_hook_events = 0;
}

HookAction on_link_damage(ModContext*, void* args, void*, void*) {
  if (observing && dusk::mods::arg<daAlink_c*>(args, 0) != nullptr &&
      dusk::mods::arg<int>(args, 1) > 0)
    pending_damage = true;
  return HOOK_CONTINUE;
}

void on_player_bomb(ModContext*, void*, void* retval, void*) {
  if (observing && dusk::ra::tp::created_player_bomb(retval))
    pending_player_bomb = true;
}

HookAction on_flight_item_get(ModContext*, void* args, void*, void*) {
  auto* link = dComIfGp_getPlayer(0);
  if (!observing || link == nullptr ||
      std::strcmp(dComIfGp_getStartStageName(), "F_SP115") != 0 ||
      fopAcM_GetRoomNo(link) != 1)
    return HOOK_CONTINUE;
  const auto item = dusk::mods::arg<u8>(args, 0);
  if (link != nullptr &&
      reinterpret_cast<daAlink_c*>(link)->checkGrabGlide() &&
      item >= dItemNo_GREEN_RUPEE_e && item <= dItemNo_SILVER_RUPEE_e)
    ++pending_flight_rupee_gets;
  return HOOK_CONTINUE;
}

struct FortressActors {
  bool key = false;
  bool carrier = false;
  bool alert = false;
};

bool near(float actual, float expected) {
  return actual > expected - 0.5f && actual < expected + 0.5f;
}

void* collect_fortress_actor(void* actor, void* data) {
  auto& found = *static_cast<FortressActors*>(data);
  const auto name = fopAcM_GetName(actor);
  const auto pos = fopAcM_GetPosition_p(static_cast<fopAc_ac_c*>(actor));
  if (fopAcM_GetRoomNo(static_cast<fopAc_ac_c*>(actor)) != 1)
    return nullptr;
  if (name == fpcNm_OBJ_KEY_e &&
      fopAcM_GetParam(actor) == 0xffffffffu &&
      near(pos->x, 4470.0f) && near(pos->y, 300.0f) &&
      near(pos->z, -2950.0f))
    found.key = true;
  if (name == fpcNm_E_RD_e) {
    auto* rd = reinterpret_cast<e_rd_class*>(actor);
    const bool exact = fopAcM_GetParam(actor) == 0xff00f308u &&
                       near(pos->x, 4470.0f) && near(pos->y, 260.0f) &&
                       near(pos->z, -2950.0f);
    if (exact && rd->actor_set == 0)
      found.carrier = true;
    const bool standard = rd->action >= 3 && rd->action <= 7;
    const bool patrol = (rd->action == 51 || rd->action == 52) &&
                        (rd->mode == 10 || rd->mode == 11);
    found.alert |= standard || patrol;
  }
  return nullptr;
}

struct FlightActors {
  bool exact_chest = false;
};

void* collect_flight_actor(void* actor, void* data) {
  auto& found = *static_cast<FlightActors*>(data);
  if (fopAcM_GetName(actor) != fpcNm_TBOX_e)
    return nullptr;
  auto* chest = reinterpret_cast<daTbox_c*>(actor);
  const auto pos = fopAcM_GetPosition_p(static_cast<fopAc_ac_c*>(actor));
  found.exact_chest |=
      chest->getTboxNo() == 29 &&
      fopAcM_GetParam(actor) == 0xff114741u &&
      near(pos->x, 224.6f) && near(pos->y, 1406.6f) &&
      near(pos->z, 4862.5f);
  return nullptr;
}

struct BonzaiHit {
  bool terminal = false;
};

void* collect_bonzai_projectile(void* actor, void* data) {
  auto& found = *static_cast<BonzaiHit*>(data);
  if (found.terminal || fopAcM_GetName(actor) != fpcNm_E_MK_BO_e)
    return nullptr;
  auto* projectile = reinterpret_cast<e_mk_bo_class*>(actor);
  if (fopAcM_GetRoomNo(&projectile->enemy) != 51 ||
      !projectile->ccAtSph.ChkAtHit() ||
      projectile->ccAtSph.ChkAtShieldHit() ||
      projectile->ccAtSph.GetAtHitAc() == nullptr ||
      fopAcM_GetName(projectile->ccAtSph.GetAtHitAc()) != fpcNm_ALINK_e)
    return nullptr;
  auto* parent = reinterpret_cast<e_mk_class*>(
      fopAcM_SearchByID(projectile->enemy.parentActorID));
  found.terminal =
      parent != nullptr && fopAcM_GetName(&parent->actor) == fpcNm_E_MK_e &&
      fopAcM_GetRoomNo(&parent->actor) == 51 &&
      parent->unkFlag4 == 5 && projectile->field_0x5f8 == 10;
  return nullptr;
}

HookAction on_hookshot_pos_pre(ModContext*, void* args, void*, void*) {
  auto* link = dusk::mods::arg<daAlink_c*>(args, 0);
  hookshot_shoot_before =
      link != nullptr && link->checkHookshotShootReturnMode();
  return HOOK_CONTINUE;
}

void on_hookshot_pos_post(ModContext*, void* args, void*, void*) {
  auto* link = dusk::mods::arg<daAlink_c*>(args, 0);
  if (observing && link != nullptr && !hookshot_shoot_before &&
      link->checkHookshotShootReturnMode())
    pending_clawshot_launch = true;
  hookshot_shoot_before = false;
}

HookAction on_bow_action_pre(ModContext*, void* args, void*, void*) {
  bow_arrow_before = fpcM_ERROR_PROCESS_ID_e;
  auto* link = dusk::mods::arg<daAlink_c*>(args, 0);
  if (link == nullptr)
    return HOOK_CONTINUE;
  auto* arrow = static_cast<daArrow_c*>(
      fopAcM_SearchByID(link->getItemID()));
  if (arrow != nullptr && fopAcM_GetName(arrow) == fpcNm_ARROW_e &&
      arrow->checkWait())
    bow_arrow_before = fopAcM_GetID(arrow);
  return HOOK_CONTINUE;
}

void on_bow_action_post(ModContext*, void*, void*, void*) {
  auto* arrow = static_cast<daArrow_c*>(
      fopAcM_SearchByID(bow_arrow_before));
  if (observing && arrow != nullptr) {
    const auto state = fopAcM_GetParam(arrow);
    if (state == 1 || state == 2)
      ++pending_arrow_shots;
  }
  bow_arrow_before = fpcM_ERROR_PROCESS_ID_e;
}

HookAction on_boar_force_get_off_pre(ModContext*, void* args, void*, void*) {
  if (!observing)
    return HOOK_CONTINUE;
  auto* link = dusk::mods::arg<daAlink_c*>(args, 0);
  if (link != nullptr && link->mProcID == daAlink_c::PROC_HORSE_RUN)
    pending_boar_throw_off = true;
  if (link != nullptr && std::strcmp(dComIfGp_getStartStageName(), "F_SP102") == 0 &&
      dComIfG_play_c::getLayerNo(0) == 4 && !dComIfGp_event_runCheck()) {
    struct Candidate { bool active = false; daAlink_c* link = nullptr; };
    Candidate candidate;
    candidate.link = link;
    fopAcM_Search([](void* actor, void* data) -> void* {
      if (fopAcM_GetName(actor) != fpcNm_E_RD_e)
        return nullptr;
      auto* rider = reinterpret_cast<e_rd_class*>(actor);
      auto* boar = reinterpret_cast<e_wb_class*>(
          fopAcM_SearchByID(rider->boar_id));
      auto& result = *static_cast<Candidate*>(data);
      result.active = rider->actor_set == 2 && boar != nullptr &&
          fopAcM_GetName(reinterpret_cast<fopAc_ac_c*>(boar)) == fpcNm_E_WB_e &&
          rider->action == 13 && boar->action == 15 &&
          reinterpret_cast<daAlink_c*>(dComIfGp_getPlayer(0)) == result.link &&
          result.link->checkHorseRide();
      return result.active ? actor : nullptr;
    }, &candidate);
    if (candidate.active)
      pending_bridge_force_get_off = true;
  }
  return HOOK_CONTINUE;
}

std::uint64_t unix_time_ms() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());
}

void* find_puppy_carrying(void* actor, void*) {
  auto* puppy = static_cast<do_class*>(actor);
  return fopAcM_GetName(actor) == fpcNm_DO_e && puppy->mAction == ACT_CARRY
             ? actor
             : nullptr;
}

void* find_cucco_playing(void* actor, void*) {
  auto* cucco = static_cast<ni_class*>(actor);
  return fopAcM_GetName(actor) == fpcNm_NI_e &&
                 cucco->mAction == ACTION_PLAY_e
             ? actor
             : nullptr;
}

void* find_golden_cucco_message(void* actor, void*) {
  auto* cucco = static_cast<ni_class*>(actor);
  return fopAcM_GetName(actor) == fpcNm_NI_e && cucco->checkGold() &&
                 cucco->mAction == ACTION_MESSAGE_e
             ? actor
             : nullptr;
}

void* find_hena_ejection(void* actor, void*) {
  auto* henna = static_cast<npc_henna_class*>(actor);
  return fopAcM_GetName(actor) == fpcNm_NPC_HENNA_e &&
                 henna->cam_mode == 11 && henna->field_0x5be == 2 &&
                 henna->field_0x7b7 >= 4
             ? actor
             : nullptr;
}

std::unique_ptr<dusk::ra::tp::ProviderCore> make_core(
    MappingIndex mapping) {
  using dusk::ra::tp::AttemptRule;
  using dusk::ra::tp::EdgeRule;
  using dusk::ra::tp::ProviderCore;
  using dusk::ra::tp::StateRule;
  const auto& spec = kMappingSpecs[mapping];
  if (spec.state_bit >= 0) {
    return std::make_unique<ProviderCore>(
        kGameHash, kProviderVersion, EdgeRule{},
        StateRule{spec.detector_id, spec.detector_id, true, true});
  }
  if (spec.achievement_id == 421546)
    return std::make_unique<ProviderCore>(
        kGameHash, kProviderVersion, EdgeRule{}, StateRule{},
        AttemptRule{"duel-of-warriors", "ganondorf-duel"});
  return std::make_unique<ProviderCore>(
      kGameHash, kProviderVersion,
      EdgeRule{spec.detector_id, spec.detector_id});
}

bool reset_provider(std::uint64_t generation) {
  for (std::size_t i = 0; i < kMappingCount; ++i) {
    auto& runtime = runtimes[i];
    runtime.core = make_core(static_cast<MappingIndex>(i));
    if (!runtime.core || !runtime.core->reset_generation(generation))
      return false;
    runtime.pending.reset();
    runtime.event_sequence = 1;
    runtime.retry_frames = 0;
    runtime.submitted = false;
  }
  detectors.reset();
  boss_attempts.reset();
  advanced_boss_attempts.reset();
  zant_attempts.reset();
  zant_mortal_draw_attempts.reset();
  challenge_attempts.reset();
  v019_attempts.reset();
  special_mappings.reset();
  final_mappings.reset();
  pending_damage = false;
  pending_player_bomb = false;
  pending_clawshot_launch = false;
  hookshot_shoot_before = false;
  bow_arrow_before = fpcM_ERROR_PROCESS_ID_e;
  pending_arrow_shots = 0;
  pending_flight_rupee_gets = 0;
  last_flight_chest_saved = false;
  pending_boar_throw_off = false;
  pending_bridge_force_get_off = false;
  previous_arrows = 0;
  milestone_state.reset();
  lost_post_state.reset();
  pending_hook_events = 0;
  pending_lost_post_events = 0;
  pumpkin_actor_id = fpcM_ERROR_PROCESS_ID_e;
  pending_goron_toss_ids.clear();
  pending_trill_return = false;
  provider_generation = generation;
  observing = false;
  return true;
}

bool enqueue(MappingIndex mapping, dusk::ra::tp::EventKind kind,
             const char* value) {
  auto& runtime = runtimes[mapping];
  return runtime.core->enqueue(
      {runtime.event_sequence++, provider_generation, kind, value});
}

bool has_duel_event(const dusk::ra::tp::DetectionFrame& frame) {
  return std::any_of(
      frame.events.begin(), frame.events.end(), [](auto event) {
        return event == dusk::ra::tp::DetectionEvent::GanondorfDuelBegin ||
               event == dusk::ra::tp::DetectionEvent::GanondorfDuelFail ||
               event == dusk::ra::tp::DetectionEvent::GanondorfDuelComplete;
      });
}

const char* edge_detector_id(dusk::ra::tp::DetectionEvent event) {
  using dusk::ra::tp::DetectionEvent;
  switch (event) {
    case DetectionEvent::EponaTamed: return "epona-tamed";
    case DetectionEvent::HaloComplete: return "halo-complete";
    case DetectionEvent::PuppyFetchComplete: return "puppy-fetch-both";
    case DetectionEvent::BalloonScoreReached:
      return "balloon-score-61454";
    case DetectionEvent::GoatHerdingUnderOneMinute:
      return "goat-herding-under-one-minute";
    case DetectionEvent::RapidRideScoreReached:
      return "rapid-ride-score-25";
    case DetectionEvent::SkullfishCaught:
      return "catch-skullfish";
    case DetectionEvent::BombfishCaught:
      return "catch-bombfish";
    case DetectionEvent::RupeeBagCaught:
      return "catch-rupee-bag";
    case DetectionEvent::EmptyCanCaught:
      return "catch-empty-can";
    case DetectionEvent::TwigCaught:
      return "catch-twig";
    case DetectionEvent::WheelCaught:
      return "catch-wheel";
    case DetectionEvent::RecordBassCaught:
      return "record-bass";
    case DetectionEvent::RecordLoachCaught:
      return "record-loach";
    case DetectionEvent::RecordPikeCaught:
      return "record-pike";
    case DetectionEvent::RecordCatfishCaught:
      return "record-catfish";
    case DetectionEvent::LoachReleased:
      return "loach-released";
    case DetectionEvent::LureHeartCaught:
      return "lure-heart";
    case DetectionEvent::PuppyCarried:
      return "puppy-carried";
    case DetectionEvent::CuccoControlled:
      return "cucco-controlled";
    case DetectionEvent::BarnesWaterDrop:
      return "barnes-water-drop";
    case DetectionEvent::GoldenCuccoMessage:
      return "golden-cucco-message";
    case DetectionEvent::HenaEjection:
      return "hena-ejection";
    case DetectionEvent::SecondBootCaught:
      return "second-boot";
    case DetectionEvent::GanondorfFinished:
      return "ganondorf-finished";
    case DetectionEvent::ArmogohmaEyeSmash: return "armogohma-eye-smash";
    case DetectionEvent::GanondorfFishingDistraction: return "ganondorf-fishing-distraction";
    case DetectionEvent::HeartOfGold: return "heart-of-gold";
    case DetectionEvent::PowerOfGold: return "power-of-gold";
    case DetectionEvent::TrillNestegg: return "trill-nestegg";
    case DetectionEvent::TrillOneRupee: return "trill-one-rupee";
    case DetectionEvent::TrillPeace: return "trill-peace";
    case DetectionEvent::PumpkinRegrown: return "pumpkin-regrown";
    case DetectionEvent::LostPostComplete: return "lost-post-everywhere";
    case DetectionEvent::DiababaComplete: return "diababa-no-spit-no-damage";
    case DetectionEvent::FyrusComplete: return "fyrus-heavy-boots";
    case DetectionEvent::MorpheelComplete: return "morpheel-no-damage";
    case DetectionEvent::ArgorokComplete: return "argorok-no-damage-no-armor";
    case DetectionEvent::BeastGanonComplete: return "beast-ganon-no-wolf";
    case DetectionEvent::OokComplete: return "ook-clean-boomerang";
    case DetectionEvent::DangoroComplete: return "dangoro-clean-grabs";
    case DetectionEvent::DekuToadComplete: return "deku-toad-no-bombs";
    case DetectionEvent::DeathSwordComplete: return "death-sword-clean";
    case DetectionEvent::BlizzetaComplete: return "blizzeta-clean-iron-ball";
    case DetectionEvent::BossAttemptFail:
    case DetectionEvent::GanondorfDuelBegin:
    case DetectionEvent::GanondorfDuelFail:
    case DetectionEvent::GanondorfDuelComplete:
      return nullptr;
    case DetectionEvent::StallordCleanComplete:
      return "stallord-clean";
    case DetectionEvent::DarkhammerCleanComplete:
      return "darkhammer-clean";
    case DetectionEvent::TempleOfTimeDarknutComplete:
      return "temple-of-time-darknut-clean";
    case DetectionEvent::ArmogohmaCleanComplete:
      return "armogohma-clean";
    case DetectionEvent::PhantomZantCleanComplete:
      return "phantom-zant-clean";
    case DetectionEvent::ZantAllFormsComplete:
      return "zant-all-forms-clean";
    case DetectionEvent::ZantMortalDrawComplete:
      return "zant-mortal-draw-boots";
    case DetectionEvent::TrillGuestDismissed:
      return "trill-guest-dismissed";
    case DetectionEvent::RollingGoronsComplete:
      return "rolling-gorons-seven";
    case DetectionEvent::WagonCleanComplete:
      return "wagon-clean-route";
    case DetectionEvent::PuppetHundredComplete:
      return "skull-kid-puppets-100";
    case DetectionEvent::StonePuzzleTwelveComplete:
      return "stone-puzzle-12";
    case DetectionEvent::SkullKidFirstTimedComplete:
      return "skull-kid-first-220s";
    case DetectionEvent::SkullKidSecondTimedComplete:
      return "skull-kid-second-230s";
    case DetectionEvent::HyruleCastleBulblinBootsComplete:
      return "hyrule-castle-bulblin-boots";
    case DetectionEvent::PuppetZeldaBottleComplete:
      return "puppet-zelda-empty-bottle";
    case DetectionEvent::DarkRiderTimedComplete:
      return "dark-rider-60s";
    case DetectionEvent::FyrusThreeArrowsComplete:
      return "fyrus-three-arrows";
    case DetectionEvent::FortressBulblinCleanComplete:
      return "fortress-bulblin-clean";
    case DetectionEvent::AeralfosCleanComplete:
      return "aeralfos-city-clean";
    case DetectionEvent::SumoBoComplete:
      return "sumo-bo";
    case DetectionEvent::SumoGoronComplete:
      return "sumo-goron";
    case DetectionEvent::BridgeBulblinComplete:
      return "bridge-bulblin";
    case DetectionEvent::FireAndFlameComplete:
      return "fire-and-flame";
    case DetectionEvent::FortressKeyComplete:
      return "fortress-key";
    case DetectionEvent::FlightByFowlComplete:
      return "flight-by-fowl";
  case DetectionEvent::IzaPaidComplete:
      return "iza-paid";
    case DetectionEvent::GhostRatsComplete: return "ghost-rats";
    case DetectionEvent::TimedBulblinComplete: return "timed-bulblin";
    case DetectionEvent::BridgeDuelComplete: return "bridge-duel";
    case DetectionEvent::BridgeDuelFail: return nullptr;
    case DetectionEvent::TempleOfTreasuresComplete:
    case DetectionEvent::PrettyGoodComplete:
    case DetectionEvent::PrettyGoodFail:
    case DetectionEvent::MorpheelSwitchComplete:
    case DetectionEvent::CuccosComplete:
      return nullptr;
  }
  return nullptr;
}

bool update_mapping(MappingIndex mapping,
                    const dusk::ra::tp::DetectionFrame& frame) {
  using dusk::ra::tp::DetectionEvent;
  using dusk::ra::tp::EventKind;
  const auto achievement_id = kMappingSpecs[mapping].achievement_id;
  for (const auto event : frame.events) {
    const char* edge_id = edge_detector_id(event);
    if (edge_id && std::strcmp(kMappingSpecs[mapping].detector_id, edge_id) == 0 &&
        !enqueue(mapping, EventKind::Edge, edge_id))
      return false;
    if (achievement_id == 421546) {
      if (event == DetectionEvent::GanondorfDuelBegin &&
          !enqueue(mapping, EventKind::AttemptBegin, "ganondorf-duel"))
        return false;
      if (event == DetectionEvent::GanondorfDuelFail &&
          !enqueue(mapping, EventKind::AttemptFail, "ganondorf-duel"))
        return false;
      if (event == DetectionEvent::GanondorfDuelComplete &&
          !enqueue(mapping, EventKind::AttemptComplete, "ganondorf-duel"))
        return false;
    }
  }

  const auto& spec = kMappingSpecs[mapping];
  const char* state =
      spec.state_bit >= 0 &&
              dusk::ra::tp::has_persistent_state(
                  frame.persistent_states,
                  static_cast<dusk::ra::tp::PersistentState>(spec.state_bit))
          ? spec.detector_id
          : "";
  const bool duel = frame.ganondorf_attempt_active || has_duel_event(frame);
  const dusk::ra::tp::Snapshot snapshot{
      provider_generation, state,
      achievement_id == 421546 && duel ? "ganondorf-duel" : "",
      kMappingSpecs[mapping].evidence, frame.save_loaded};
  auto& runtime = runtimes[mapping];
  if (!runtime.core->update(snapshot))
    return false;

  auto facts = runtime.core->drain_facts();
  if (facts.empty())
    return true;
  if (facts.size() != 1 || runtime.pending || submission_sequence == 0)
    return false;
  const std::uint64_t occurred = unix_time_ms();
  if (occurred == 0)
    return false;
  runtime.pending =
      PendingFact{std::move(facts.front()), occurred, submission_sequence++};
  runtime.retry_frames = 300;
  return true;
}

std::uint8_t bottle_count() {
  std::uint8_t count = 0;
  for (int i = 0; i < dSv_player_item_c::BOTTLE_MAX; ++i) {
    if (dComIfGs_getItem(SLOT_11 + i, false) != dItemNo_NONE_e)
      ++count;
  }
  return count;
}

dusk::ra::tp::PersistentStates persistent_states() {
  using dusk::ra::tp::PersistentState;
  dusk::ra::tp::PersistentStates states;
  auto set = [&states](PersistentState state, bool present) {
    states.set(static_cast<std::size_t>(state), present);
  };
  set(PersistentState::FaronLight, dComIfGs_isDarkClearLV(0) != 0);
  set(PersistentState::ForestFusedShadow, dComIfGs_isCollectCrystal(0));
  set(PersistentState::EldinLight, dComIfGs_isDarkClearLV(1) != 0);
  set(PersistentState::GoronFusedShadow, dComIfGs_isCollectCrystal(1));
  set(PersistentState::LanayruLight, dComIfGs_isDarkClearLV(2) != 0);
  set(PersistentState::LakebedFusedShadow, dComIfGs_isCollectCrystal(2));
  set(PersistentState::ArbiterMirrorShard, dComIfGs_isCollectMirror(0));
  set(PersistentState::SnowpeakMirrorShard, dComIfGs_isCollectMirror(1));
  set(PersistentState::TimeMirrorShard, dComIfGs_isCollectMirror(2));
  set(PersistentState::SkyMirrorShard, dComIfGs_isCollectMirror(3));
  static constexpr std::array<std::uint16_t, 7> kSkillBits{
      dSv_event_flag_c::F_0338, dSv_event_flag_c::F_0339,
      dSv_event_flag_c::F_0340, dSv_event_flag_c::F_0341,
      dSv_event_flag_c::F_0342, dSv_event_flag_c::F_0343,
      dSv_event_flag_c::F_0344};
  set(PersistentState::AllHiddenSkills,
      std::all_of(kSkillBits.begin(), kSkillBits.end(), [](auto bit) {
        return dComIfGs_isEventBit(bit) != 0;
      }));
  set(PersistentState::AllHearts, dComIfGs_getMaxLife() >= 100);
  std::uint8_t bomb_bags = 0;
  for (int i = 0; i < dSv_player_item_c::BOMB_BAG_MAX; ++i) {
    if (dComIfGs_getItem(SLOT_15 + i, false) != dItemNo_NONE_e)
      ++bomb_bags;
  }
  set(PersistentState::AllBombBags,
      bomb_bags == dSv_player_item_c::BOMB_BAG_MAX);
  set(PersistentState::MagicArmor,
      dComIfGs_isItemFirstBit(dItemNo_ARMOR_e) != 0);
  bool all_fish = true;
  for (std::uint8_t i = 0; i < 6; ++i)
    all_fish = all_fish && dComIfGs_getFishNum(i) != 0;
  set(PersistentState::AllFish, all_fish);
  set(PersistentState::MasterSword,
      dComIfGs_isCollectSword(COLLECT_MASTER_SWORD) != 0);
  set(PersistentState::ReturnedToZelda,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0250) != 0);
  set(PersistentState::ShadMysterySolved,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0302) != 0);
  set(PersistentState::AllBugsDelivered,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0379) != 0);
  set(PersistentState::JovaniCured,
      dComIfGs_getPohSpiritNum() >= 60 &&
          dComIfGs_isEventBit(dSv_event_flag_c::F_0390) != 0);
  set(PersistentState::OrdonAggregate,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0516) &&
      dComIfGs_isEventBit(dSv_event_flag_c::F_0519) &&
      dComIfGs_isEventBit(dSv_event_flag_c::F_0520) &&
      dComIfGs_isEventBit(dSv_event_flag_c::F_0524) &&
      dComIfGs_isEventBit(dSv_event_flag_c::F_0530) &&
      dComIfGs_isEventBit(dSv_event_flag_c::F_0533));
  set(PersistentState::HylianShield,
      dComIfGs_isItemFirstBit(dItemNo_HYLIA_SHIELD_e) != 0);
  set(PersistentState::Hawkeye,
      dComIfGs_isItemFirstBit(dItemNo_HAWK_EYE_e) != 0);
  set(PersistentState::StarGameTwo,
      dComIfGs_getArrowMax() >= 100 &&
          dComIfGs_isEventBit(dSv_event_flag_c::F_0293) != 0);
  set(PersistentState::MaloMartTakeover,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0281) != 0);
  const bool three_heart_clear =
      dComIfGs_getMaxLife() == 15 &&
      dComIfGs_isItemFirstBit(dItemNo_ARMOR_e) == 0 &&
      bottle_count() <= 1;
  set(PersistentState::ThreeHeartGoronMines,
      three_heart_clear &&
          dComIfGs_isEventBit(dSv_event_flag_c::M_031) != 0);
  set(PersistentState::ThreeHeartLakebedTemple,
      three_heart_clear &&
          dComIfGs_isEventBit(dSv_event_flag_c::M_045) != 0);
  set(PersistentState::ThreeHeartArbitersGrounds,
      three_heart_clear &&
          dComIfGs_isEventBit(dSv_event_flag_c::F_0265) != 0);
  set(PersistentState::ThreeHeartSnowpeakRuins,
      three_heart_clear &&
          dComIfGs_isEventBit(dSv_event_flag_c::F_0266) != 0);
  set(PersistentState::ThreeHeartTempleOfTime,
      three_heart_clear &&
          dComIfGs_isEventBit(dSv_event_flag_c::F_0267) != 0);
  set(PersistentState::ThreeHeartCityInTheSky,
      three_heart_clear &&
          dComIfGs_isEventBit(dSv_event_flag_c::F_0268) != 0);
  set(PersistentState::CoralEarring,
      dComIfGs_isItemFirstBit(dItemNo_ZORAS_JEWEL_e) != 0);
  set(PersistentState::IliaMemoryRestored,
      dComIfGs_isEventBit(dSv_event_flag_c::F_288) != 0);
  set(PersistentState::CityInTheSkyEntered,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0510) != 0);
  set(PersistentState::PalaceOfTwilightCleared,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0570) != 0);
  set(PersistentState::RollgoalEight,
      dComIfGs_getEventReg(dSv_event_flag_c::KORO2_LEVEL) >= 8);
  set(PersistentState::YetaHeartPiece,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0481) != 0);
  set(PersistentState::ThreeHeartPalaceOfTwilight,
      three_heart_clear &&
          dComIfGs_isEventBit(dSv_event_flag_c::F_0570) != 0);
  set(PersistentState::TalkedToEpona,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0777) != 0);
  set(PersistentState::ColinRescued,
      dComIfGs_isEventBit(dSv_event_flag_c::M_024) != 0);
  set(PersistentState::KittyGameCleared,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0749) != 0);
  set(PersistentState::FirstZeldaMeeting,
      dComIfGs_isEventBit(dSv_event_flag_c::M_012) != 0);
  set(PersistentState::ReekfishTrailComplete,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0307) != 0);
  set(PersistentState::CaveFloor10,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0501) != 0);
  set(PersistentState::CaveFloor20,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0502) != 0);
  set(PersistentState::CaveFloor30,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0503) != 0);
  set(PersistentState::CaveFloor40,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0504) != 0);
  const bool cave_floor_50 =
      dComIfGs_isEventBit(dSv_event_flag_c::F_0505) != 0;
  set(PersistentState::CaveFloor50, cave_floor_50);
  set(PersistentState::CaveFloor50Restricted,
      cave_floor_50 && dComIfGs_getMaxLife() == 15 &&
          bottle_count() <= 1);
  set(PersistentState::SinkingLure,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0466) != 0);
  set(PersistentState::GoatsStoppedTwice,
      dComIfGs_isEventBit(dSv_event_flag_c::saveBitLabels[178]) != 0 &&
          dComIfGs_isEventBit(dSv_event_flag_c::F_0587) != 0);
  set(PersistentState::HanchStung,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0074) != 0);
  set(PersistentState::JaggleAnnoyed,
      dComIfGs_isEventBit(dSv_event_flag_c::F_0075) != 0);
  set(PersistentState::DoingAnythingForMoney,
      dusk::ra::tp::doing_anything_for_money(
          g_dComIfG_gameInfo.info.getSavedata()
                  .getSave(dStage_SaveTbl_ORDON)
                  .getBit()
                  .isItem(1) != 0,
          dComIfGs_isItemFirstBit(dItemNo_BOOMERANG_e) != 0));
  set(PersistentState::VillageSecrets,
      g_dComIfG_gameInfo.info.getSavedata()
              .getSave(dStage_SaveTbl_ELDIN)
              .getBit()
              .isItem(10) != 0);
  static constexpr std::array<std::uint8_t, 17> kGoronMinesTreasure{
      30, 28, 27, 26, 25, 24, 21, 20, 17, 16, 15, 14, 13, 12, 11, 9, 6};
  static constexpr std::array<std::uint8_t, 14> kForestTempleTreasure{
      31, 26, 25, 24, 20, 19, 9, 7, 4, 2, 1, 39, 38, 37};
  static constexpr std::array<std::uint8_t, 26> kLakebedTempleTreasure{
      30, 29, 28, 27, 25, 24, 21, 20, 19, 18, 17, 16, 15,
      14, 13, 12, 11, 10, 8, 7, 6, 5, 3, 2, 1, 0};
  static constexpr std::array<std::uint8_t, 19> kArbitersGroundsTreasure{
      30, 29, 28, 27, 26, 25, 24, 23, 21, 20, 19, 18, 17, 16, 11, 6, 5, 4, 3};
  static constexpr std::array<std::uint8_t, 17> kSnowpeakRuinsTreasure{
      25, 23, 22, 21, 20, 19, 18, 15, 14, 13, 11, 10, 7, 6, 3, 2, 1};
  static constexpr std::array<std::uint8_t, 16> kTempleOfTimeTreasure{
      12, 9, 8, 6, 5, 4, 2, 1, 0, 48, 47, 46, 45, 44, 43, 41};
  static constexpr std::array<std::uint8_t, 24> kCityInTheSkyTreasure{
      27, 26, 25, 24, 23, 22, 21, 20, 19, 18, 17, 15, 14,
      13, 12, 11, 9, 7, 6, 5, 4, 3, 2, 0};
  static constexpr std::array<std::uint8_t, 17> kPalaceOfTwilightTreasure{
      30, 29, 28, 27, 26, 25, 24, 23, 22, 7, 6, 5, 4, 3, 0, 36, 33};
  static constexpr std::array<std::uint8_t, 27> kHyruleCastleTreasure{
      30, 29, 28, 27, 26, 25, 23, 22, 21, 19, 18, 17, 16, 15,
      13, 11, 9, 8, 7, 5, 4, 2, 1, 0, 35, 34, 33};
  auto all_saved_tboxes = [](auto save_table, const auto& tboxes) {
    std::vector<bool> flags;
    flags.reserve(tboxes.size());
    for (auto id : tboxes)
      flags.push_back(g_dComIfG_gameInfo.info.getSavedata()
                          .getSave(save_table)
                          .getBit()
                          .isTbox(id) != 0);
    return dusk::ra::tp::all_persistent_flags(flags);
  };
  static constexpr std::array<std::uint8_t, 10> kGrottoPots{
      9, 8, 7, 6, 5, 4, 3, 2, 1, 0};
  set(PersistentState::GrottoPots,
      all_saved_tboxes(dStage_SaveTbl_GROTTO, kGrottoPots));
  static constexpr std::array<std::uint16_t, 15> kHenaFishingFlags{
      dSv_event_flag_c::F_0635, dSv_event_flag_c::F_0636,
      dSv_event_flag_c::F_0638, dSv_event_flag_c::F_0639,
      dSv_event_flag_c::F_0640, dSv_event_flag_c::F_0641,
      dSv_event_flag_c::F_0642, dSv_event_flag_c::F_0643,
      dSv_event_flag_c::F_0644, dSv_event_flag_c::F_0645,
      dSv_event_flag_c::F_0646, dSv_event_flag_c::F_0647,
      dSv_event_flag_c::F_0648, dSv_event_flag_c::F_0649,
      dSv_event_flag_c::F_0650};
  set(PersistentState::HenaFishingFlags,
      std::all_of(kHenaFishingFlags.begin(), kHenaFishingFlags.end(),
                  [](auto flag) { return dComIfGs_isEventBit(flag) != 0; }));
  static constexpr std::array<std::uint8_t, 14> kLakeHyliaTreasure{
      29, 28, 27, 12, 10, 8, 7, 6, 5, 4, 3, 2, 1, 0};
  set(PersistentState::HyliaTreasure,
      all_saved_tboxes(dStage_SaveTbl_LANAYRU, kLakeHyliaTreasure));
  set(PersistentState::GoronMinesTreasure,
      all_saved_tboxes(dStage_SaveTbl_LV2, kGoronMinesTreasure));
  set(PersistentState::ForestTempleTreasure,
      all_saved_tboxes(dStage_SaveTbl_LV1, kForestTempleTreasure));
  set(PersistentState::LakebedTempleTreasure,
      all_saved_tboxes(dStage_SaveTbl_LV3, kLakebedTempleTreasure));
  set(PersistentState::ArbitersGroundsTreasure,
      all_saved_tboxes(dStage_SaveTbl_LV4, kArbitersGroundsTreasure));
  set(PersistentState::SnowpeakRuinsTreasure,
      all_saved_tboxes(dStage_SaveTbl_LV5, kSnowpeakRuinsTreasure));
  set(PersistentState::TempleOfTimeTreasure,
      all_saved_tboxes(dStage_SaveTbl_LV6, kTempleOfTimeTreasure));
  static constexpr std::array<std::uint8_t, 4> kTempleOfTreasures{45, 46, 47, 48};
  set(PersistentState::TempleOfTreasures,
      all_saved_tboxes(dStage_SaveTbl_LV6, kTempleOfTreasures));
  set(PersistentState::CityInTheSkyTreasure,
      all_saved_tboxes(dStage_SaveTbl_LV7, kCityInTheSkyTreasure));
  set(PersistentState::PalaceOfTwilightTreasure,
      all_saved_tboxes(dStage_SaveTbl_LV8, kPalaceOfTwilightTreasure));
  set(PersistentState::HyruleCastleTreasure,
      all_saved_tboxes(dStage_SaveTbl_LV9, kHyruleCastleTreasure));
  static constexpr std::array<std::uint16_t, 13> kHyruleCastleTreasureRoom{
      0x0020, 0x0010, 0x0008, 0x0004, 0x0180, 0x0140, 0x0120,
      0x0108, 0x0104, 0x0102, 0x0101, 0x0280, 0x0708};
  set(PersistentState::HyruleCastleTreasureRoom,
      std::all_of(kHyruleCastleTreasureRoom.begin(),
                  kHyruleCastleTreasureRoom.end(), [](auto bit) {
                    return g_dComIfG_gameInfo.info.getSavedata()
                               .getSave(dStage_SaveTbl_LV9)
                               .getBit()
                               .isTbox(dusk::ra::tp::area_flag_tbox_id(bit)) !=
                           0;
                  }));
  return states;
}

struct ChallengeActors {
  bool goron_present = false;
  std::vector<std::uint32_t> puppet_deaths;
  std::vector<dusk::ra::tp::ActorStateObservation> statues;
};

void* collect_challenge_actor(void* actor, void* data) {
  auto& actors = *static_cast<ChallengeActors*>(data);
  const auto name = fopAcM_GetName(actor);
  if (name == fpcNm_OBJ_GRA_e &&
      actor_field<std::uint8_t>(actor, 0x0A7E) == 1) {
    actors.goron_present = true;
  } else if (name == fpcNm_E_FS_e) {
    auto* puppet = static_cast<e_fs_class*>(actor);
    if (dusk::ra::tp::genuine_puppet_death(
            puppet->mAction, puppet->mEnemy.health))
      actors.puppet_deaths.push_back(
          static_cast<std::uint32_t>(fopAcM_GetID(actor)));
  } else if (name == fpcNm_OBJ_SEKIZOA_e) {
    actors.statues.push_back({
        static_cast<std::uint32_t>(fopAcM_GetID(actor)),
        actor_field<std::uint8_t>(actor, 0x1174),
    });
  }
  return nullptr;
}

dusk::ra::tp::ChallengeFrame challenge_snapshot() {
  dusk::ra::tp::ChallengeFrame frame{};
  const char* stage = dComIfGp_getStartStageName();
  auto* trill =
      static_cast<daMyna_c*>(fopAcM_SearchByName(fpcNm_MYNA_e));
  auto* coach =
      static_cast<daNpcCoach_c*>(fopAcM_SearchByName(fpcNm_NPC_COACH_e));
  auto* skull =
      static_cast<daE_PM_c*>(fopAcM_SearchByName(fpcNm_E_PM_e));
  ChallengeActors actors;
  fopAcM_Search(collect_challenge_actor, &actors);

  frame.trill_present = trill != nullptr;
  frame.trill_angry =
      dComIfGs_isEventBit(u16(dSv_event_flag_c::saveBitLabels[802]));
  frame.trill_field_active =
      trill != nullptr && actor_field<std::uint8_t>(trill, 0x0937) != 0;
  frame.trill_return_path = pending_trill_return;
  frame.goron_scene = std::strcmp(stage, "F_SP109") == 0;
  frame.goron_actor_present = actors.goron_present;
  frame.goron_toss_ids = pending_goron_toss_ids;

  frame.coach_scene = std::strcmp(stage, "F_SP123") == 0;
  frame.coach_present = coach != nullptr;
  if (coach != nullptr) {
    auto* path = actor_field<dPath*>(coach, 0x2468);
    const int point = actor_field<int>(coach, 0x2478);
    if (path != nullptr && point >= 0 && point < path->m_num) {
      const auto& path_point = path->m_points[point];
      frame.coach_route_active = true;
      frame.coach_terminal_switch =
          path_point.mArg2 == 2 &&
          dComIfGs_isSaveDunSwitch(path_point.mArg3);
    }
    frame.coach_fire_count =
        static_cast<unsigned>(actor_field<int>(coach, 0x24C0));
    frame.coach_damage =
        static_cast<unsigned>(actor_field<int>(coach, 0x24C4));
  }
  frame.coach_switch_37 = dComIfGs_isSaveDunSwitch(0x37);
  frame.game_over = dMeter2Info_getGameOverType() != 0;

  frame.skull_scene = std::strcmp(stage, "F_SP117") == 0;
  frame.skull_present = skull != nullptr;
  if (skull != nullptr) {
    frame.skull_action = actor_field<std::uint8_t>(skull, 0x0610);
    frame.skull_puppet_delete =
        actor_field<std::uint8_t>(skull, 0x0614) != 0;
    frame.skull_stage = actor_field<std::uint8_t>(skull, 0x061A);
    frame.skull_second_encounter =
        actor_field<std::uint8_t>(skull, 0x06D8) != 0;
  }
  if (!frame.skull_puppet_delete)
    frame.puppet_death_ids = std::move(actors.puppet_deaths);

  frame.stone_scene = frame.skull_scene;
  frame.stone_goal = daNpcT_chkEvtBit(0xEB) != 0;
  frame.statues = std::move(actors.statues);
  frame.paused = dComIfGp_isPauseFlag() != 0;
  frame.monotonic_ms = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch()).count());
  return frame;
}

struct V019Bulblins {
  e_rd_class* castle = nullptr;
  e_rd_class* fortress = nullptr;
  bool fortress_stage = false;
};

struct Sp128Observation {
  unsigned count = 0;
  bool failed = false;
};

void* collect_sp128_enemy(void* actor, void* data) {
  if (fopAcM_GetName(actor) != fpcNm_E_RD_e)
    return nullptr;
  auto& observation = *static_cast<Sp128Observation*>(data);
  auto* enemy = static_cast<e_rd_class*>(actor);
  if (enemy->actor_set != 0)
    return nullptr;
  ++observation.count;
  const bool bow2_failure = enemy->action == 7 && enemy->mode >= 2;
  observation.failed |= bow2_failure ||
      enemy->action == 3 || enemy->action == 4 ||
      enemy->action == 5 || enemy->action == 6;
  return nullptr;
}

void* collect_v019_bulblin(void* actor, void* data) {
  if (fopAcM_GetName(actor) != fpcNm_E_RD_e)
    return nullptr;
  auto& bulblins = *static_cast<V019Bulblins*>(data);
  auto* rider = static_cast<e_rd_class*>(actor);
  const auto actor_set = actor_field<std::int8_t>(rider, 0x129A);
  if (actor_set == 4)
    bulblins.castle = rider;
  if (bulblins.fortress_stage && actor_set == 0 &&
      fopAcM_GetRoomNo(&rider->enemy) == 1)
    bulblins.fortress = rider;
  return nullptr;
}

dusk::ra::tp::V019Frame v019_snapshot() {
  dusk::ra::tp::V019Frame frame{};
  const char* stage = dComIfGp_getStartStageName();
  auto* link = static_cast<daAlink_c*>(daPy_getPlayerActorClass());
  auto* puppet = static_cast<e_hzelda_class*>(
      fopAcM_SearchByName(fpcNm_E_HZELDA_e));
  auto* rider = static_cast<b_gnd_class*>(
      fopAcM_SearchByName(fpcNm_B_GND_e));
  auto* fyrus = static_cast<e_fm_class*>(
      fopAcM_SearchByName(fpcNm_E_FM_e));
  auto* aeralfos = static_cast<daB_GG_c*>(
      fopAcM_SearchByName(fpcNm_B_GG_e));
  V019Bulblins bulblins;
  bulblins.fortress_stage = std::strcmp(stage, "F_SP118") == 0;
  fopAcM_Search(collect_v019_bulblin, &bulblins);

  frame.damage = pending_damage;
  frame.magic_armor =
      link != nullptr && link->checkMagicArmorWearAbility();
  frame.iron_boots = link != nullptr && link->checkEquipHeavyBoots();
  frame.sword_cut =
      link != nullptr && link->getCutType() != daPy_py_c::CUT_TYPE_NONE;
  frame.other_attack = pending_player_bomb || pending_clawshot_launch ||
                       pending_arrow_shots != 0;
  frame.arrow_shots = pending_arrow_shots;
  frame.paused = dComIfGp_isPauseFlag() != 0;
  frame.monotonic_ms = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch()).count());

  frame.castle_bulblin = bulblins.castle != nullptr;
  if (bulblins.castle != nullptr) {
    frame.castle_action =
        actor_field<std::int16_t>(bulblins.castle, 0x0972);
    frame.castle_actor_set =
        actor_field<std::int8_t>(bulblins.castle, 0x129A);
  }

  frame.puppet_zelda = puppet != nullptr;
  if (puppet != nullptr) {
    frame.puppet_action = actor_field<std::int16_t>(puppet, 0x0696);
    frame.puppet_mode = actor_field<std::int16_t>(puppet, 0x0698);
    frame.puppet_health = puppet->health;
    frame.puppet_bottle_timer =
        actor_field<std::uint8_t>(puppet, 0x1411);
    frame.puppet_sword_timer =
        actor_field<std::uint8_t>(puppet, 0x1412);
  }

  frame.dark_rider = rider != nullptr;
  if (rider != nullptr) {
    frame.dark_rider_action =
        actor_field<std::int16_t>(rider, 0x0AFE);
    frame.dark_rider_move =
        actor_field<std::int16_t>(rider, 0x05BC);
    frame.dark_rider_horse =
        actor_field<int>(rider, 0x1FC4) != 0;
  }

  frame.fyrus = fyrus != nullptr;
  if (fyrus != nullptr) {
    frame.fyrus_action = actor_field<std::int16_t>(fyrus, 0x07A2);
    frame.fyrus_mode = actor_field<std::int16_t>(fyrus, 0x07A4);
  }

  frame.fortress_bulblin = bulblins.fortress != nullptr;
  if (bulblins.fortress != nullptr) {
    frame.fortress_action =
        actor_field<std::int16_t>(bulblins.fortress, 0x0972);
    frame.fortress_health = bulblins.fortress->enemy.health;
    frame.fortress_actor_set =
        actor_field<std::int8_t>(bulblins.fortress, 0x129A);
  }

  frame.aeralfos =
      aeralfos != nullptr && std::strcmp(stage, "D_MN07B") == 0;
  if (frame.aeralfos) {
    frame.aeralfos_action =
        actor_field<std::uint8_t>(aeralfos, 0x05C5);
    frame.aeralfos_subaction =
        actor_field<std::uint8_t>(aeralfos, 0x05C6);
    frame.aeralfos_mode =
        actor_field<std::uint8_t>(aeralfos, 0x05C7);
    frame.aeralfos_type =
        actor_field<std::uint8_t>(aeralfos, 0x0690);
    frame.aeralfos_health = aeralfos->health;
  }
  return frame;
}

struct SpecialPuppyObservation {
  std::uint32_t key = 0;
  bool food = false;
};

struct GhostObservation {
  std::vector<std::uint8_t> edges;
  std::array<std::int16_t, 22> modes{};
  std::array<bool, 22> present{};
};

int ghost_position(int room, const cXyz& pos) {
  static const cXyz placements[] = {
      {-3775,2025,-250},{-4150,2000,-550},{-3850,2025,-850},
      {-4000,2025,-700},{-3925,2025,-250},{-4000,2025,-850},
      {-4225,2025,-775},{-4225,2025,-250},{-3225,22.4376f,-7075},
      {-3075,2,-7425},{-3300,26.5735f,-7250},{375,2,-13000},
      {200,61.2298f,-13550},{900,2,-13500},{750,2,-13150},
      {625,2,-13650},{2350,3150,2550},{2350,3150,3150},
      {1150,3150,3150},{1150,3150,1950},{-50,3150,1950},
      {-50,3150,3380}};
  static constexpr int rooms[] = {3,3,3,3,3,3,3,3,9,9,9,9,9,9,9,9,12,12,12,12,12,12};
  for (unsigned i = 0; i < 22; ++i)
    if (rooms[i] == room && std::abs(pos.x - placements[i].x) < 1.0f &&
        std::abs(pos.y - placements[i].y) < 1.0f &&
        std::abs(pos.z - placements[i].z) < 1.0f)
      return static_cast<int>(i);
  return -1;
}

void* collect_ghost(void* actor, void* data) {
  if (fopAcM_GetName(actor) != fpcNm_E_GS_e ||
      fopAcM_GetParam(actor) != 0xffffffff)
    return nullptr;
  auto* ghost = static_cast<e_gs_class*>(actor);
  const int key = ghost_position(
          fopAcM_GetRoomNo(static_cast<fopAc_ac_c*>(actor)),
          ghost->enemy.home.pos);
  if (key >= 0) {
    auto& observation = *static_cast<GhostObservation*>(data);
    observation.present[key] = true;
    observation.modes[key] = ghost->mode;
  }
  return nullptr;
}

struct FinalRiderObservation {
  e_rd_class* rider = nullptr;
  e_wb_class* boar = nullptr;
};

void* collect_final_rider(void* actor, void* data) {
  if (fopAcM_GetName(actor) != fpcNm_E_RD_e)
    return nullptr;
  auto* rider = reinterpret_cast<e_rd_class*>(actor);
  auto& observation = *static_cast<FinalRiderObservation*>(data);
  const auto layer = dComIfG_play_c::getLayerNo(0);
  if ((layer == 0 && rider->actor_set != 1) ||
      (layer == 4 && rider->actor_set != 2))
    return nullptr;
  auto* boar = reinterpret_cast<e_wb_class*>(
      fopAcM_SearchByID(rider->boar_id));
  if (boar == nullptr || fopAcM_GetName(boar) != fpcNm_E_WB_e)
    return nullptr;
  observation = {rider, boar};
  return actor;
}

dusk::ra::tp::FinalMappingFrame final_mapping_snapshot(
    bool loaded, bool throw_off) {
  dusk::ra::tp::FinalMappingFrame frame{};
  frame.loaded = loaded;
  frame.active = dComIfGp_getPlayer(0) != nullptr;
  GhostObservation ghosts;
  static std::array<std::int16_t, 22> previous_ghost_modes{};
  static std::array<bool, 22> previous_ghost_present{};
  if (loaded)
    previous_ghost_present.fill(false);
  if (std::strcmp(dComIfGp_getStartStageName(), "D_MN09") == 0)
    fopAcM_Search(collect_ghost, &ghosts);
  for (std::size_t i = 0; i < ghosts.modes.size(); ++i) {
    if (ghosts.present[i] && previous_ghost_present[i] &&
        previous_ghost_modes[i] == 2 && ghosts.modes[i] == 3)
      frame.ghost_edges.push_back(static_cast<std::uint8_t>(i));
    previous_ghost_modes[i] = ghosts.modes[i];
    previous_ghost_present[i] = ghosts.present[i];
  }
  frame.ghosts_all = true;
  FinalRiderObservation rider_observation;
  fopAcM_Search(collect_final_rider, &rider_observation);
  auto* rider = rider_observation.rider;
  auto* boar = rider_observation.boar;
  const char* stage = dComIfGp_getStartStageName();
  if (rider != nullptr && boar != nullptr && std::strcmp(stage, "F_SP102") == 0) {
    frame.timed_rider = dComIfG_play_c::getLayerNo(0) == 0 &&
        rider->actor_set == 1;
    frame.timed_rider_action = rider->action;
    frame.timed_leader_action = boar->action;
    frame.timed_leader_demo_mode = boar->demo_mode;
    frame.timed_leader_lap = boar->lap_num;
    frame.bridge_rider = dComIfG_play_c::getLayerNo(0) == 4 &&
        rider->actor_set == 2;
    frame.bridge_rider_action = rider->action;
    frame.bridge_leader_action = boar->action;
    frame.bridge_leader_lap = boar->lap_num;
    auto* link = reinterpret_cast<daAlink_c*>(dComIfGp_getPlayer(0));
    frame.bridge_on_horse = link != nullptr && link->checkHorseRide();
  }
  frame.event_running = dComIfGp_event_runCheck();
  frame.timed_scene = std::strcmp(stage, "F_SP102") == 0 &&
      dComIfG_play_c::getLayerNo(0) == 0;
  frame.bridge_scene = std::strcmp(stage, "F_SP102") == 0 &&
      dComIfG_play_c::getLayerNo(0) == 4;
  frame.boar_force_get_off = throw_off;
  frame.monotonic_ms = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch()).count());
  return frame;
}

void* collect_special_puppy(void* actor, void* data) {
  if (fopAcM_GetName(actor) != fpcNm_DO_e)
    return nullptr;
  auto& observation = *static_cast<SpecialPuppyObservation*>(data);
  auto* puppy = static_cast<do_class*>(actor);
  const int room = fopAcM_GetRoomNo(static_cast<fopAc_ac_c*>(actor));
  const auto flow = static_cast<std::uint32_t>(puppy->mFlowID);
  const auto params = fopAcM_GetParam(actor);
  if (room == 2 && flow == 1508 && params == 0x0000ff18)
    observation.key = 1;
  else if (room == 4 && flow == 1509 && params == 0x0000ff09)
    observation.key = 2;
  else
    return nullptr;
  observation.food = puppy->mAction == ACT_FOOD &&
                     (puppy->mMode == 20 || puppy->mMode == 21) &&
                     puppy->mFoodInMouth == 1;
  return nullptr;
}

dusk::ra::tp::SpecialFrame special_snapshot() {
  dusk::ra::tp::SpecialFrame frame{};
  auto* link = static_cast<daAlink_c*>(daPy_getPlayerActorClass());
  frame.stage = dComIfGp_getStartStageName();
  frame.horse_run = link != nullptr &&
                    link->mProcID == daAlink_c::PROC_HORSE_RUN;
  frame.epona_rescued = dComIfGs_isEventBit(dSv_event_flag_c::M_023) != 0;
  frame.horse_throw_off = pending_boar_throw_off;
  frame.bow_game_attempting = daNpcT_chkTmpBit(64) != 0;
  frame.bow_target_hit = daNpcT_chkTmpBit(8) != 0;
  frame.bow_game_complete = dComIfGs_isEventBit(dSv_event_flag_c::M_042) != 0;
  frame.hawkeye_used = dComIfGs_isEventBit(dSv_event_flag_c::M_043) != 0 ||
                       (link != nullptr &&
                        link->mEquipItem == dItemNo_HAWK_ARROW_e) ||
                       dComIfGp_checkPlayerStatus0(0, 0x200000) != 0;
  frame.bow_arrow_shots = pending_arrow_shots;
  SpecialPuppyObservation puppy;
  if (std::strcmp(frame.stage, "F_SP116") == 0)
    fopAcM_Search(collect_special_puppy, &puppy);
  frame.puppy_key = puppy.key;
  frame.puppy_food_complete = puppy.food;
  return frame;
}

dusk::ra::tp::NativeSnapshot native_snapshot() {
  auto* link = static_cast<daAlink_c*>(daPy_getPlayerActorClass());
  const bool title =
      fopAcM_SearchByName(fpcNm_TITLE_e) != nullptr;
  auto* ganondorf =
      static_cast<b_gnd_class*>(
          fopAcM_SearchByName(fpcNm_B_GND_e));
  auto* armogohma = static_cast<b_gm_class*>(
      fopAcM_SearchByName(fpcNm_B_GM_e));
  auto* stallord =
      static_cast<daB_DS_c*>(fopAcM_SearchByName(fpcNm_B_DS_e));
  auto* darkhammer =
      static_cast<e_th_class*>(fopAcM_SearchByName(fpcNm_E_TH_e));
  auto* darknut =
      static_cast<daB_TN_c*>(fopAcM_SearchByName(fpcNm_B_TN_e));
  auto* phantom_zant =
      static_cast<daE_PZ_c*>(fopAcM_SearchByName(fpcNm_E_PZ_e));
  auto* zant = fopAcM_SearchByName(fpcNm_B_ZANT_e);
  auto* diababa = static_cast<b_bq_class*>(fopAcM_SearchByName(fpcNm_B_BQ_e));
  auto* fyrus = static_cast<e_fm_class*>(fopAcM_SearchByName(fpcNm_E_FM_e));
  auto* morpheel = static_cast<b_ob_class*>(fopAcM_SearchByName(fpcNm_B_OB_e));
  auto* argorok = static_cast<daB_DR_c*>(fopAcM_SearchByName(fpcNm_B_DR_e));
  auto* beast_ganon =
      static_cast<daB_MGN_c*>(fopAcM_SearchByName(fpcNm_B_MGN_e));
  auto* ook = reinterpret_cast<e_mk_class*>(fopAcM_SearchByName(fpcNm_E_MK_e));
  auto* dangoro = static_cast<e_gob_class*>(fopAcM_SearchByName(fpcNm_E_GOB_e));
  auto* deku = static_cast<daE_DT_c*>(fopAcM_SearchByName(fpcNm_E_DT_e));
  auto* death = static_cast<daE_VA_c*>(fopAcM_SearchByName(fpcNm_E_VT_e));
  auto* blizzeta = static_cast<daB_YO_c*>(fopAcM_SearchByName(fpcNm_B_YO_e));
  auto* wb = reinterpret_cast<e_wb_class*>(fopAcM_SearchByName(fpcNm_E_WB_e));
  auto* raca = static_cast<daNpc_Raca_c*>(
      fopAcM_SearchByName(fpcNm_NPC_RACA_e));
  Sp128Observation sp128;
  const bool sp128_stage = std::strcmp(dComIfGp_getStartStageName(),
                                       "F_SP128") == 0 &&
      dComIfGp_roomControl_getStayNo() == 0 &&
      dComIfG_play_c::getLayerNo(0) == 0;
  if (sp128_stage)
    fopAcM_Search(collect_sp128_enemy, &sp128);
  const auto* player = static_cast<const daPy_py_c*>(link);
  dusk::ra::tp::NativeSnapshot::BossFrame boss_frame{};
  boss_frame.diababa = diababa != nullptr;
  boss_frame.action = diababa != nullptr ? diababa->mAction : 0;
  boss_frame.mode = diababa != nullptr ? diababa->mMode : 0;
  boss_frame.anim_frame = diababa != nullptr && diababa->mpMorf != nullptr
                              ? diababa->mpMorf->getFrame()
                              : 0.0f;
  boss_frame.fyrus = fyrus != nullptr;
  boss_frame.heavy_boots =
      player != nullptr && player->checkEquipHeavyBoots();
  boss_frame.morpheel = morpheel != nullptr;
  boss_frame.anim_id = morpheel != nullptr ? morpheel->mAnmID : 0;
  boss_frame.argorok = argorok != nullptr;
  boss_frame.argorok_dead =
      argorok != nullptr &&
      actor_field<std::int32_t>(argorok, 0x0708) == 13;
  boss_frame.beast_ganon = beast_ganon != nullptr;
  boss_frame.beast_ganon_dead =
      beast_ganon != nullptr &&
      actor_field<std::uint8_t>(beast_ganon, 0x0AF9) ==
          daB_MGN_c::ACTION_DEATH_e;
  boss_frame.magic_armor =
      link != nullptr && link->checkMagicArmorWearAbility();
  boss_frame.now_wolf = player != nullptr && player->checkNowWolf();
  boss_frame.wolf = player != nullptr && player->checkWolf();
  boss_frame.damage = pending_damage;
  boss_frame.ook = ook != nullptr;
  boss_frame.ook_action = ook != nullptr ? ook->action : 0;
  boss_frame.boomerang_id =
      ook != nullptr ? static_cast<std::int32_t>(ook->boomerangId) : 0;
  boss_frame.dangoro = dangoro != nullptr;
  boss_frame.dangoro_action = dangoro != nullptr ? dangoro->mAction : 0;
  boss_frame.deku_toad = deku != nullptr;
  boss_frame.deku_dead = deku != nullptr ? deku->isDead() : 0;
  boss_frame.death_sword = death != nullptr;
  boss_frame.death_sword_action =
      death != nullptr ? actor_field<std::int32_t>(death, 0x131C) : 0;
  boss_frame.blizzeta = blizzeta != nullptr;
  boss_frame.blizzeta_action =
      blizzeta != nullptr ? actor_field<std::int32_t>(blizzeta, 0x0F70) : 0;
  boss_frame.player_bomb = pending_player_bomb;
  boss_frame.clawshot_launch = pending_clawshot_launch;
  boss_frame.iron_ball_throws =
      link != nullptr && link->mProcID == daAlink_c::PROC_IRON_BALL_THROW;
  const auto arrows = dComIfGs_getArrowNum();
  boss_frame.arrow_shots = arrows < previous_arrows ? previous_arrows - arrows : 0;
  previous_arrows = arrows;
  auto advanced = dusk::ra::tp::NativeSnapshot::AdvancedBossFrame{};
  advanced.stallord = stallord != nullptr;
  advanced.stallord_arg0 =
      stallord != nullptr ? actor_field<std::uint8_t>(stallord, 0x0856) : 0;
  advanced.stallord_action =
      stallord != nullptr ? actor_field<std::uint16_t>(stallord, 0x0680) : 0;
  advanced.stallord_phase =
      stallord != nullptr ? actor_field<std::uint8_t>(stallord, 0x0852) : 0;
  advanced.stallord_dead =
      stallord != nullptr && actor_field<std::uint8_t>(stallord, 0x0850) != 0;
  advanced.darkhammer = darkhammer != nullptr;
  advanced.darkhammer_action =
      darkhammer != nullptr ? actor_field<std::uint16_t>(darkhammer, 0x0686)
                            : 0;
  advanced.darknut_temple = darknut != nullptr;
  advanced.darknut_action_mode1 =
      darknut != nullptr ? actor_field<std::uint16_t>(darknut, 0x06F0) : 0;
  advanced.darknut_type =
      darknut != nullptr ? actor_field<std::uint8_t>(darknut, 0x0AA5) : 0;
  advanced.armogohma = armogohma != nullptr;
  advanced.armogohma_disappear =
      armogohma != nullptr && armogohma->mIsDisappear != 0;
  advanced.phantom_zant = phantom_zant != nullptr;
  advanced.phantom_zant_action =
      phantom_zant != nullptr
          ? actor_field<std::uint16_t>(phantom_zant, 0x0680)
          : 0;
  dusk::ra::tp::NativeSnapshot::ZantFrame zant_frame{};
  zant_frame.present = zant != nullptr;
  zant_frame.phase = zant != nullptr
                         ? actor_field<std::uint8_t>(zant, 0x06FB)
                         : 0;
  zant_frame.action = zant != nullptr
                          ? actor_field<std::uint16_t>(zant, 0x06D4)
                          : 0;
  zant_frame.damage = pending_damage;
  zant_frame.magic_armor = boss_frame.magic_armor;
  advanced.damage = pending_damage;
  advanced.magic_armor = boss_frame.magic_armor;
  advanced.clawshot_launch = pending_clawshot_launch;
  const auto cut_type = player != nullptr ? player->getCutType() : 0;
  advanced.sword_cut = cut_type != daPy_py_c::CUT_TYPE_NONE;
  advanced.mortal_draw =
      cut_type == daPy_py_c::CUT_TYPE_MORTAL_DRAW_A ||
      cut_type == daPy_py_c::CUT_TYPE_MORTAL_DRAW_B;
  advanced.iron_boots = boss_frame.heavy_boots;
  zant_frame.sword_cut = advanced.sword_cut;
  zant_frame.mortal_draw = advanced.mortal_draw;
  zant_frame.iron_boots = advanced.iron_boots;
  dusk::ra::tp::FishingCatch fishing_catch =
      dusk::ra::tp::FishingCatch::None;
  dusk::ra::tp::FishingKind fish_kind = dusk::ra::tp::FishingKind::None;
  bool fish_record = false;
  bool fish_catch_flow = false;
  auto* rod = reinterpret_cast<dmg_rod_class*>(
      fopAcM_SearchByName(fpcNm_MG_ROD_e));
  const bool armogohma_eye_smash =
      armogohma != nullptr &&
      armogohma->mAction == kArmogohmaActionDrop &&
      (armogohma->mMode == 2 || armogohma->mMode == 3) &&
      armogohma->mHitCount >= 3;
  const bool fishing_distraction =
      ganondorf != nullptr && !ganondorf->checkRide() &&
      ganondorf->mMoveMode == 5 && rod != nullptr && rod->action != 0;
  const auto monotonic_ms = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count());
  auto* sumo_wrestler =
      link != nullptr ? link->mCargoCarryAcKeep.getActor() : nullptr;
  const bool sumo_present =
      link != nullptr && sumo_wrestler != nullptr &&
      link->mProcID >= daAlink_c::PROC_SUMOU_READY &&
      link->mProcID <= daAlink_c::PROC_SUMOU_WIN_LOSE;
  const bool sumo_bo = sumo_present &&
      static_cast<daNpcWrestler_c*>(sumo_wrestler)->getWrestlerType() == 0;
  const bool sumo_second = sumo_bo
      ? dComIfGs_isEventBit(dSv_event_flag_c::saveBitLabels[231]) &&
        !dComIfGs_isEventBit(dSv_event_flag_c::saveBitLabels[471])
      : !dComIfGs_isEventBit(dSv_event_flag_c::M_029);
  const bool sumo_win = sumo_present &&
      link->mProcID == daAlink_c::PROC_SUMOU_WIN_LOSE &&
      link->mProcVar2.field_0x300c != 0;
  const bool sumo_grab = link != nullptr &&
      link->mProcVar3.field_0x300e == 0x15;
  const bool bridge_present = std::strcmp(dComIfGp_getStartStageName(),
                                          "F_SP123") == 0 && wb != nullptr;
  const bool bridge_ikki = bridge_present && wb->action == ACT_B_IKKI2;
  const bool bridge_north = bridge_ikki && link != nullptr &&
      link->current.pos.z < -14500.0f;
  const bool bridge_terminal = bridge_present && wb->action == ACT_B_IKKI2_END;
  auto* henna = reinterpret_cast<npc_henna_class*>(
      fopAcM_SearchByName(fpcNm_NPC_HENNA_e));
  const bool puppy_carrying =
      fopAcM_Search(find_puppy_carrying, nullptr) != nullptr;
  const bool cucco_playing =
      fopAcM_Search(find_cucco_playing, nullptr) != nullptr;
  auto* barnes = reinterpret_cast<daNpc_Bans_c*>(
      fopAcM_SearchByName(fpcNm_NPC_BANS_e));
  const bool golden_cucco_message =
      fopAcM_Search(find_golden_cucco_message, nullptr) != nullptr;
  const bool hena_ejection =
      fopAcM_Search(find_hena_ejection, nullptr) != nullptr;
  const auto barnes_water =
      barnes == nullptr
          ? dusk::ra::tp::BarnesWaterState::Absent
          : barnes->mDropWaterTimer != 0
                ? dusk::ra::tp::BarnesWaterState::Active
                : dusk::ra::tp::BarnesWaterState::Complete;
  if (rod != nullptr && rod->msg_flow_state == 1) {
    auto* fish = reinterpret_cast<mg_fish_class*>(
        fopAcM_SearchByID(rod->mg_fish_id));
    if (fish != nullptr) {
      fish_catch_flow = true;
      fish_record = rod->field_0x14c0 != 0;
      switch (fish->mKind2) {
        case 0: fish_kind = dusk::ra::tp::FishingKind::Bass; break;
        case 1: fish_kind = dusk::ra::tp::FishingKind::Loach; break;
        case 2: fish_kind = dusk::ra::tp::FishingKind::Pike; break;
        case 3: fish_kind = dusk::ra::tp::FishingKind::Catfish; break;
        default: break;
      }
      switch (fish->mCaughtType) {
        case MG_CATCH_BT:
          fishing_catch = dusk::ra::tp::FishingCatch::Boot;
          break;
        case MG_CATCH_SG:
          fishing_catch = dusk::ra::tp::FishingCatch::Skullfish;
          break;
        case MG_CATCH_BB:
          fishing_catch = dusk::ra::tp::FishingCatch::Bombfish;
          break;
        case MG_CATCH_LH:
          fishing_catch = dusk::ra::tp::FishingCatch::RupeeBag;
          break;
        case MG_CATCH_KN:
          fishing_catch = dusk::ra::tp::FishingCatch::EmptyCan;
          break;
        case MG_CATCH_ED:
          fishing_catch = dusk::ra::tp::FishingCatch::Twig;
          break;
        case MG_CATCH_SY:
          fishing_catch = dusk::ra::tp::FishingCatch::Wheel;
          break;
        default:
          break;
      }
    }
  }
  return {
      link != nullptr && !title,
      morpheel != nullptr && dComIfGs_isSaveDunSwitch(4),
      dComIfGs_isItemFirstBit(dItemNo_PACHINKO_e) != 0,
      bottle_count(),
      static_cast<std::uint32_t>(dComIfGs_getBalloonScore()),
      ganondorf != nullptr && !ganondorf->checkRide(),
      link != nullptr && link->mProcID == daAlink_c::PROC_GANON_FINISH,
      armogohma != nullptr ? static_cast<std::uint8_t>(armogohma->mHitCount) : std::uint8_t{0},
      armogohma_eye_smash,
      fishing_distraction,
      dComIfGp_isPauseFlag() != 0,
      monotonic_ms,
      dComIfGs_getLife(),
      dComIfGs_getMaxLife(),
      dComIfGs_isItemFirstBit(dItemNo_ARMOR_e) != 0,
      dComIfGs_getSelectEquipClothes() == dItemNo_ARMOR_e,
      dComIfGs_getRupee(),
      persistent_states(),
      std::strcmp(dComIfGp_getStartStageName(), "F_SP00") == 0,
      static_cast<std::uint8_t>(dMeter2Info_getNowCount()),
      static_cast<std::uint8_t>(dMeter2Info_getMaxCount()),
      static_cast<std::uint32_t>(dMeter2Info_getTimeMs()),
      link != nullptr &&
          link->mProcID >= daAlink_c::PROC_CANOE_RIDE &&
          link->mProcID <= daAlink_c::PROC_CANOE_KANDELAAR_POUR,
      fishing_catch,
      henna != nullptr,
      fish_catch_flow,
      fish_kind,
      fish_record,
      rod != nullptr && rod->msg_flow_state == 2 &&
          dMsgObject_getSelectCursorPos() != 0,
      rod != nullptr && henna != nullptr &&
          rod->action == ACTION_LURE_HEART,
      puppy_carrying,
      cucco_playing,
      barnes_water,
      golden_cucco_message,
      hena_ejection,
      boss_frame,
      advanced,
      zant_frame,
      false,
      morpheel != nullptr,
      morpheel != nullptr && morpheel->mCoreBattleMode != 0,
      morpheel != nullptr && morpheel->mAction == 0,
      raca != nullptr,
      raca != nullptr && actor_field<std::uint8_t>(raca, 0x0F80) == 0,
      dComIfGs_isTmpBit(dSv_event_tmp_flag_c::tempBitLabels[72]) != 0,
      std::strcmp(dComIfGp_getStartStageName(), "F_SP128") == 0,
      static_cast<bool>(dComIfGs_isSaveDunSwitch(0xE0)),
      sp128.count,
      sp128.failed,
      sumo_present,
      sumo_bo,
      sumo_second,
      sumo_grab,
      sumo_win,
      bridge_present,
      bridge_north,
      bridge_terminal,
  };
}

ModResult submit_pending() {
  for (std::size_t i = 0; i < kMappingCount; ++i) {
    auto& runtime = runtimes[i];
    if (!runtime.pending || runtime.submitted)
      continue;
    if (runtime.retry_frames++ < 300)
      continue;
    runtime.retry_frames = 0;

    RaFactSubmission submission = RA_FACT_SUBMISSION_INIT;
    submission.achievement_id = kMappingSpecs[i].achievement_id;
    std::copy(runtime.pending->fact.fingerprint.begin(),
              runtime.pending->fact.fingerprint.end(),
              submission.fact_fingerprint);
    submission.occurred_at_unix_ms =
        runtime.pending->occurred_at_unix_ms;
    submission.monotonic_sequence = runtime.pending->sequence;
    submission.evidence = reinterpret_cast<const std::uint8_t*>(
        runtime.pending->fact.evidence.data());
    submission.evidence_size = runtime.pending->fact.evidence.size();
    const ModResult result =
        svc_ra->submit_fact(mod_ctx, provider_handle, &submission);
    if (result == MOD_OK || result == MOD_CONFLICT) {
      runtime.pending.reset();
      runtime.submitted = true;
    } else if (result == MOD_ERROR || result == MOD_INVALID_ARGUMENT) {
      return result;
    }
  }
  return MOD_OK;
}

void clear_runtime() {
  for (auto& runtime : runtimes) {
    runtime.pending.reset();
    runtime.core.reset();
    runtime.retry_frames = 0;
    runtime.event_sequence = 1;
    runtime.submitted = false;
  }
  detectors.reset();
  boss_attempts.reset();
  advanced_boss_attempts.reset();
  zant_attempts.reset();
  zant_mortal_draw_attempts.reset();
  challenge_attempts.reset();
  v019_attempts.reset();
  milestone_achievements.reset();
  pending_damage = false;
  pending_player_bomb = false;
  pending_clawshot_launch = false;
  hookshot_shoot_before = false;
  bow_arrow_before = fpcM_ERROR_PROCESS_ID_e;
  pending_arrow_shots = 0;
  previous_arrows = 0;
  milestone_state.reset();
  pending_hook_events = 0;
  pumpkin_actor_id = fpcM_ERROR_PROCESS_ID_e;
  provider_generation = 0;
  observing = false;
}

}  // namespace

extern "C" {

MOD_EXPORT ModResult mod_initialize(ModError*) {
  if (!svc_ra || !svc_hook)
    return MOD_UNAVAILABLE;
  if (RA_HOOK_PRE(&daMyna_c::byebye_talk_init, RaTrillTransactionHook,
          svc_hook, on_trill_transaction) != MOD_OK ||
      RA_HOOK_PRE(static_cast<EventResetHookTarget>(&dEvt_control_c::reset), RaEventResetHook,
          svc_hook, on_event_reset_pre) != MOD_OK ||
      RA_HOOK_POST(&daMyna_c::attack_fly2_move, RaTrillAttackHook,
          svc_hook, on_trill_attack_return) != MOD_OK ||
      RA_HOOK_POST(&daObj_GrA_c::checkThrow, RaGoronThrowHook,
          svc_hook, on_goron_throw_return) != MOD_OK ||
      RA_HOOK_PRE(&daAlink_c::setDamagePoint, RaLinkDamageHook,
          svc_hook, on_link_damage) != MOD_OK ||
      RA_HOOK_POST(&daObj_Pumpkin_c::crash, RaPumpkinCrashHook,
          svc_hook, on_pumpkin_crash) != MOD_OK ||
      RA_HOOK_POST(&dBomb_c::createNormalBombPlayer, RaNormalBombHook,
          svc_hook, on_player_bomb) != MOD_OK ||
      RA_HOOK_POST(&dBomb_c::createWaterBombPlayer, RaWaterBombHook,
          svc_hook, on_player_bomb) != MOD_OK ||
      RA_HOOK_POST(&dBomb_c::createInsectBombPlayer, RaInsectBombHook,
          svc_hook, on_player_bomb) != MOD_OK ||
      RA_HOOK_PRE(&daAlink_c::setHookshotPos, RaHookshotPosHook,
          svc_hook, on_hookshot_pos_pre) != MOD_OK ||
      RA_HOOK_POST(&daAlink_c::setHookshotPos, RaHookshotPosHook,
          svc_hook, on_hookshot_pos_post) != MOD_OK ||
      RA_HOOK_PRE(&daAlink_c::checkUpperItemActionBow, RaBowActionHook,
          svc_hook, on_bow_action_pre) != MOD_OK ||
      RA_HOOK_POST(&daAlink_c::checkUpperItemActionBow, RaBowActionHook,
          svc_hook, on_bow_action_post) != MOD_OK ||
      RA_HOOK_PRE(&daAlink_c::boarForceGetOff, RaBoarForceGetOffHook,
          svc_hook, on_boar_force_get_off_pre) != MOD_OK ||
      RA_HOOK_PRE(&execItemGet, RaFlightItemGetHook,
          svc_hook, on_flight_item_get) != MOD_OK)
    return MOD_UNAVAILABLE;
  for (std::size_t i = 0; i < kMappingCount; ++i) {
    mappings[i] = RA_MAPPING_DEFINITION_INIT;
    mappings[i].achievement_id = kMappingSpecs[i].achievement_id;
    const auto definition_digest =
        dusk::ra::core::sha256(kMappingSpecs[i].revision, 32);
    std::copy(definition_digest.begin(), definition_digest.end(),
              mappings[i].expected_definition_sha256);
    mapping_revisions[i] = kMappingSpecs[i].revision;
    mapping_flags[i] =
        kMappingSpecs[i].live_ready ? RA_MAPPING_LIVE_READY : 0;
  }
  RaProviderDesc descriptor = RA_PROVIDER_DESC_INIT;
  descriptor.game_id = 3934;
  descriptor.console_id = 16;
  descriptor.mappings = mappings.data();
  descriptor.mapping_count = mappings.size();
  descriptor.mapping_revisions = mapping_revisions.data();
  descriptor.mapping_flags = mapping_flags.data();
  return svc_ra->register_provider(mod_ctx, &descriptor, &provider_handle);
}

MOD_EXPORT ModResult mod_update(ModError*) {
  try {
    if (!svc_ra || provider_handle == RA_AWARD_INVALID_HANDLE)
      return MOD_UNAVAILABLE;
    RaProviderState state = RA_PROVIDER_STATE_INIT;
    if (svc_ra->get_state(mod_ctx, provider_handle, &state) != MOD_OK)
      return MOD_OK;
    if (state.provider_generation == 0)
      return MOD_OK;
    if (!runtimes[0].core ||
        provider_generation != state.provider_generation) {
      if (!reset_provider(state.provider_generation))
        return MOD_ERROR;
    }
    if (state.session_state != RA_SESSION_ACTIVE) {
      detectors.reset();
      advanced_boss_attempts.reset();
      zant_attempts.reset();
      zant_mortal_draw_attempts.reset();
      challenge_attempts.reset();
      v019_attempts.reset();
      special_mappings.reset();
      final_mappings.reset();
      boss_attempts.reset();
      pending_damage = false;
      pending_player_bomb = false;
      pending_clawshot_launch = false;
      hookshot_shoot_before = false;
      bow_arrow_before = fpcM_ERROR_PROCESS_ID_e;
      pending_arrow_shots = 0;
      pending_flight_rupee_gets = 0;
      last_flight_chest_saved = false;
      pending_boar_throw_off = false;
      pending_bridge_force_get_off = false;
      previous_arrows = 0;
      milestone_state.reset();
      lost_post_state.reset();
      pending_hook_events = 0;
      pending_lost_post_events = 0;
      pumpkin_actor_id = fpcM_ERROR_PROCESS_ID_e;
      pending_goron_toss_ids.clear();
      pending_trill_return = false;
      observing = false;
      return MOD_OK;
    }

    auto native = native_snapshot();
    if (!observing && native.gameplay)
      native.save_loaded = true;
    native.boss.loaded = native.save_loaded;
    auto frame = detectors.update(native);
    dusk::ra::tp::MilestoneFrame milestone{};
    milestone.loaded = native.save_loaded;
    const char* stage = dComIfGp_getStartStageName();
    if (stage != nullptr && std::strcmp(stage, "D_MN05B") == 0) {
      BonzaiHit hit{};
      fopAcM_Search(collect_bonzai_projectile, &hit);
      milestone.fire_terminal = hit.terminal;
    }
    auto* player = dComIfGp_getPlayer(0);
    FortressActors fortress{};
    milestone.fortress_scene =
        stage != nullptr && std::strcmp(stage, "F_SP118") == 0 &&
        player != nullptr && fopAcM_GetRoomNo(player) == 1 &&
        dComIfG_play_c::getLayerNo(0) == 0;
    if (milestone.fortress_scene)
      fopAcM_Search(collect_fortress_actor, &fortress);
    milestone.fortress_key_situation = fortress.key && fortress.carrier;
    milestone.key_count = dComIfGs_getKeyNum();
    milestone.fortress_alert = fortress.alert;
    FlightActors flight{};
    milestone.flight_context =
        stage != nullptr && std::strcmp(stage, "F_SP115") == 0 &&
        player != nullptr && fopAcM_GetRoomNo(player) == 1;
    if (milestone.flight_context)
      fopAcM_Search(collect_flight_actor, &flight);
    const bool chest_saved = dComIfGs_isTbox(29) != 0;
    milestone.glide =
        player != nullptr && std::strcmp(stage, "F_SP115") == 0 &&
        fopAcM_GetRoomNo(player) == 1 &&
        reinterpret_cast<daAlink_c*>(player)->checkGrabGlide();
    milestone.qualifying_rupee_gets = pending_flight_rupee_gets;
    milestone.flight_chest_edge =
        flight.exact_chest && chest_saved && !last_flight_chest_saved;
    last_flight_chest_saved = chest_saved;
    milestone.iza_first_offence =
        dComIfGs_isEventBit(dSv_event_flag_c::saveBitLabels[568]) != 0;
    milestone.iza_demand =
        dComIfGs_isEventBit(dSv_event_flag_c::saveBitLabels[569]) != 0;
    milestone.iza_gameplay =
        native.gameplay && !dComIfGp_event_runCheck();
    pending_flight_rupee_gets = 0;
    for (const auto event : milestone_achievements.update(milestone))
      frame.events.push_back(event);
    for (const auto event : lost_post_state.update(
             {pending_lost_post_events, native.save_loaded}))
      frame.events.push_back(event);
    pending_lost_post_events = 0;
    for (const auto event : boss_attempts.update(native.boss))
      frame.events.push_back(event);
    native.advanced_boss.loaded = native.save_loaded;
    for (const auto event : advanced_boss_attempts.update(native.advanced_boss))
      frame.events.push_back(event);
    native.zant.loaded = native.save_loaded;
    for (const auto event : zant_attempts.update(native.zant))
      frame.events.push_back(event);
    for (const auto event : zant_mortal_draw_attempts.update(native.zant))
      frame.events.push_back(event);
    auto challenge = challenge_snapshot();
    challenge.loaded = native.save_loaded;
    for (const auto event : challenge_attempts.update(challenge))
      frame.events.push_back(event);
    auto v019 = v019_snapshot();
    v019.loaded = native.save_loaded;
    for (const auto event : v019_attempts.update(v019))
      frame.events.push_back(event);
    auto special = special_snapshot();
    special.loaded = native.save_loaded;
    for (const auto event : special_mappings.update(special))
      frame.events.push_back(event);
    for (const auto event : final_mappings.update(
             final_mapping_snapshot(native.save_loaded,
                                     pending_bridge_force_get_off)))
      frame.events.push_back(event);
    pending_goron_toss_ids.clear();
    pending_trill_return = false;
    pending_damage = false;
    pending_player_bomb = false;
    pending_clawshot_launch = false;
    pending_arrow_shots = 0;
    pending_boar_throw_off = false;
    pending_bridge_force_get_off = false;
    observing = native.gameplay;
    if (!native.gameplay) {
      boss_attempts.reset();
      advanced_boss_attempts.reset();
      zant_attempts.reset();
      zant_mortal_draw_attempts.reset();
      challenge_attempts.reset();
      v019_attempts.reset();
      final_mappings.reset();
      pending_bridge_force_get_off = false;
      pending_damage = false;
      pending_player_bomb = false;
      pending_clawshot_launch = false;
      hookshot_shoot_before = false;
      bow_arrow_before = fpcM_ERROR_PROCESS_ID_e;
      pending_arrow_shots = 0;
      pending_flight_rupee_gets = 0;
      last_flight_chest_saved = false;
      previous_arrows = 0;
      milestone_state.reset();
      lost_post_state.reset();
      pending_hook_events = 0;
      pending_lost_post_events = 0;
      pumpkin_actor_id = fpcM_ERROR_PROCESS_ID_e;
      pending_goron_toss_ids.clear();
      pending_trill_return = false;
      return MOD_OK;
    }
    auto* trill = reinterpret_cast<daMyna_c*>(
        fopAcM_SearchByName(fpcNm_MYNA_e));
    observe_trill_attack(trill, native.save_loaded);
    if (pumpkin_actor_id != fpcM_ERROR_PROCESS_ID_e) {
      auto* pumpkin = reinterpret_cast<daObj_Pumpkin_c*>(
          fopAcM_SearchByID(pumpkin_actor_id));
      queue_hook_events(milestone_state.update_pumpkin(
          {pumpkin, pumpkin != nullptr ? pumpkin->getType() : 0u,
           pumpkin != nullptr ? pumpkin->scale.x : 0.0f,
           native.save_loaded}));
      if (pumpkin == nullptr)
        pumpkin_actor_id = fpcM_ERROR_PROCESS_ID_e;
    }
    append_hook_events(frame);
    for (std::size_t i = 0; i < kMappingCount; ++i) {
      if ((mapping_flags[i] & RA_MAPPING_LIVE_READY) != 0 &&
          !runtimes[i].submitted &&
          !update_mapping(static_cast<MappingIndex>(i), frame))
        return MOD_ERROR;
    }
    return submit_pending();
  } catch (...) {
    return MOD_ERROR;
  }
}

MOD_EXPORT ModResult mod_shutdown(ModError*) {
  clear_runtime();
  if (!svc_ra || provider_handle == RA_AWARD_INVALID_HANDLE)
    return MOD_OK;
  const std::uint64_t handle = provider_handle;
  provider_handle = RA_AWARD_INVALID_HANDLE;
  return svc_ra->unregister_provider(mod_ctx, handle);
}

}
