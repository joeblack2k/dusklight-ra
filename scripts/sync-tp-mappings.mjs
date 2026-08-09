#!/usr/bin/env node

import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import {
  outputPath as registryPath,
  renderMappingRegistry,
} from "./tp-mapping-registry.mjs";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const catalogPath = path.join(root, "generated", "ra-game-3934.json");
const outputPath = path.join(
  root,
  "src",
  "ra-integration",
  "mods",
  "tp_gz2e01_ra",
  "mappings.json",
);
const providerLoadSmokeCase = "thor-provider-v0.26.0-load-smoke";

const persistent = (
  detector_id,
  state_bit,
  predicate,
  evidence,
  category = "state",
  positive_traces = ["tests/fixtures/tp-provider/persistent-positive.trace"],
  negative_traces = ["tests/fixtures/tp-provider/persistent-negative.trace"],
) => ({
  detector_id,
  state_bit,
  status: "implemented",
  category,
  allow_on_load: true,
  allow_on_load_reason:
    "The persisted save value proves the achievement condition.",
  predicate,
  evidence,
  validation: {
    positive_traces,
    negative_traces,
    device_cases: [],
  },
});

const initial = new Map([
  [398931, { detector_id: "ghost-rats", status: "implemented", category: "session", allow_on_load: false,
    predicate: "D_MN09 rooms 3,9,12: exactly 22 E_gs actors with params 0xffffffff; public mode 2-to-3 edge; exact home positions; one active session",
    evidence: "native:D_MN09:E_gs:22:params=0xffffffff:mode2->3:home.pos",
    validation: { positive_traces: ["tests/fixtures/tp-provider/398931-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/398931-negative.trace"], device_cases: [] } }],
  [419994, {...persistent("ordon-aggregate", 72,
    "F0516,F0519,F0520,F0524,F0530,F0533 all durable true",
    "native:save:event-bits:F0516,F0519,F0520,F0524,F0530,F0533:aggregate",
    "aggregate", ["tests/fixtures/tp-provider/419994-positive.trace"],
    ["tests/fixtures/tp-provider/419994-negative.trace"]),
    allow_on_load_reason: "Durable save bits F0516, F0519, F0520, F0524, F0530, and F0533 are all true."}],
  [420679, { detector_id: "timed-bulblin", status: "implemented", category: "attempt", allow_on_load: false,
    predicate: "F_SP102 layer0 E3_2005=1 linked E_WB ACT_B_RUN demo_mode0; fresh rider ACTION_KIBA_END within 60000ms",
    evidence: "native:F_SP102:layer0:E3_2005=1:E_WB:ACT_B_RUN:ACTION_KIBA_END:60000ms",
    validation: { positive_traces: ["tests/fixtures/tp-provider/420679-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/420679-negative.trace"], device_cases: [] } }],
  [420680, { detector_id: "bridge-duel", status: "implemented", category: "attempt", allow_on_load: false,
    predicate: "F_SP102 layer4 IKKI=2 linked E_WB; player horse; fresh ACTION_IKKI_END with lap_num exactly 2; typed boarForceGetOff fails",
    evidence: "native:F_SP102:layer4:IKKI=2:E_WB:lap_num=2:ACTION_IKKI_END:boarForceGetOff",
    validation: { positive_traces: ["tests/fixtures/tp-provider/420680-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/420680-negative.trace"], device_cases: [] } }],
  [417742, {
    detector_id: "fire-and-flame", status: "implemented", category: "edge",
    allow_on_load: false,
    predicate: "D_MN05B room51 exact E_MK_BO direct ChkAtHit, not ChkAtShieldHit, hits ALINK; typed E_MK parent unkFlag4=5 and projectile field_0x5f8=10 terminal proof",
    evidence: "native:D_MN05B:room51:E_MK/E_MK_BO:ccAtSph.ChkAtHit:!ChkAtShieldHit:ALINK:unkFlag4=5:field_0x5f8=10",
    validation: {positive_traces: ["tests/fixtures/tp-provider/417742-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/417742-negative.trace", "tests/fixtures/tp-provider/417742-negative-shield.trace", "tests/fixtures/tp-provider/417742-negative-load.trace"], device_cases: []},
  }],
  [419978, {
    detector_id: "fortress-key", status: "implemented", category: "edge",
    allow_on_load: false,
    predicate: "F_SP118 room1 layer0 exact Obj_key and E_RD carrier at the specified positions/params; fresh dComIfGs_getKeyNum rise; standard/patrol alert actions fail",
    evidence: "native:F_SP118:room1:layer0:Obj_key+E_RD:exact-params-positions:key-count-rise:alert-actions",
    validation: {positive_traces: ["tests/fixtures/tp-provider/419978-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/419978-negative.trace", "tests/fixtures/tp-provider/419978-negative-alert.trace", "tests/fixtures/tp-provider/419978-negative-load.trace"], device_cases: []},
  }],
  [419982, {
    detector_id: "flight-by-fowl", status: "implemented", category: "attempt",
    allow_on_load: false,
    predicate: "F_SP115 room1; typed execItemGet GREEN_RUPEE through SILVER_RUPEE while daAlink_c::checkGrabGlide; five gets then fresh exact Tbox29/TRES tboxB1 edge",
    evidence: "native:F_SP115:room1:execItemGet:GREEN..SILVER:checkGrabGlide:5:Tbox29:tboxB1",
    validation: {positive_traces: ["tests/fixtures/tp-provider/419982-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/419982-negative.trace", "tests/fixtures/tp-provider/419982-negative-item.trace", "tests/fixtures/tp-provider/419982-negative-load.trace"], device_cases: []},
  }],
  [420002, {
    detector_id: "iza-paid", status: "implemented", category: "sequence",
    allow_on_load: false,
    predicate: "F_SP112 durable F0568/F0569 edges; second demand requires F0568; refusal requires post-event gameplay with F0569 true; later fresh F0569 fall pays",
    evidence: "native:F_SP112:durable:F0568:F0569:event8:post-demand-gameplay:refusal:payment-fall",
    validation: {positive_traces: ["tests/fixtures/tp-provider/420002-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/420002-negative.trace", "tests/fixtures/tp-provider/420002-negative-immediate-payment.trace", "tests/fixtures/tp-provider/420002-negative-load.trace"], device_cases: []},
  }],
  [419977, {
    detector_id: "epona-tamed",
    status: "implemented", category: "attempt", allow_on_load: false,
    predicate: "FRESH daAlink_c::PROC_HORSE_RUN while M_023 clear; daAlink_c::boarForceGetOff fails; fresh M_023 rise completes",
    evidence: "native:daAlink_c:PROC_HORSE_RUN:boarForceGetOff:M_023",
    validation: {positive_traces: ["tests/fixtures/tp-provider/419977-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/419977-negative.trace", "tests/fixtures/tp-provider/419977-negative-load.trace"], device_cases: []},
  }],
  [419979, {
    detector_id: "halo-complete",
    status: "implemented", category: "attempt", allow_on_load: false,
    predicate: "F_SP109; fresh T_0064 rise while M_042 clear; exactly one typed arrow shot, no Hawkeye/T_008/M_043; fresh M_042 rise completes",
    evidence: "native:F_SP109:T_0064:T_008:M_042:M_043:pending_arrow_shots",
    validation: {positive_traces: ["tests/fixtures/tp-provider/419979-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/419979-negative.trace", "tests/fixtures/tp-provider/419979-negative-hawkeye.trace", "tests/fixtures/tp-provider/419979-negative-second-shot.trace", "tests/fixtures/tp-provider/419979-negative-load.trace"], device_cases: []},
  }],
  [419997, {
    detector_id: "puppy-fetch-both",
    status: "implemented", category: "session", allow_on_load: false,
    predicate: "F_SP116 exact do_class puppies room2 flow1508 params0000ff18 and room4 flow1509 params0000ff09; ACT_FOOD->mode20/21 with mFoodInMouth=1; award second distinct puppy",
    evidence: "native:F_SP116:do_class:room2:flow1508:param0000ff18:room4:flow1509:param0000ff09:ACT_FOOD:mFoodInMouth",
    validation: {positive_traces: ["tests/fixtures/tp-provider/419997-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/419997-negative.trace", "tests/fixtures/tp-provider/419997-negative-room1.trace", "tests/fixtures/tp-provider/419997-negative-load.trace"], device_cases: []},
  }],
  [411048, {
    detector_id: "ook-clean-boomerang",
    status: "implemented", category: "boss-attempt", allow_on_load: false,
    predicate: "e_mk_class/fpcNm_E_MK_e present edge; boomerangId creation rising count <=2; ACTION_E_DEMO=30 completes; damage fails",
    evidence: "native:boss-attempt:Ook:e_mk_class:fpcNm_E_MK_e:boomerangId:unkFlag4=7:action=30",
    validation: {positive_traces: ["tests/fixtures/tp-provider/411048-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/411048-negative-limit.trace", "tests/fixtures/tp-provider/411048-negative-damage.trace", "tests/fixtures/tp-provider/411048-negative-loaded.trace", "tests/fixtures/tp-provider/411048-negative-actor-loss.trace"], device_cases: []},
  }],
  [411131, {
    detector_id: "dangoro-clean-grabs",
    status: "implemented", category: "boss-attempt", allow_on_load: false,
    predicate: "e_gob_class/fpcNm_E_GOB_e present edge; ACTION_GLAB=8 rising entries <=3; ACTION_END=10 completes; damage fails",
    evidence: "native:boss-attempt:Dangoro:e_gob_class:fpcNm_E_GOB_e:mAction@0x656:8-to-10",
    validation: {positive_traces: ["tests/fixtures/tp-provider/411131-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/411131-negative-limit.trace", "tests/fixtures/tp-provider/411131-negative-damage.trace", "tests/fixtures/tp-provider/411131-negative-loaded.trace", "tests/fixtures/tp-provider/411131-negative-actor-loss.trace"], device_cases: []},
  }],
  [411421, {
    detector_id: "deku-toad-no-bombs",
    status: "implemented", category: "boss-attempt", allow_on_load: false,
    predicate: "daE_DT_c/fpcNm_E_DT_e present edge; nonnull post-return from createNormalBombPlayer/createWaterBombPlayer/createInsectBombPlayer fails; public isDead completes; damage fails",
    evidence: "native:boss-attempt:Deku-Toad:daE_DT_c:isDead:post-return:createNormalBombPlayer:createWaterBombPlayer:createInsectBombPlayer",
    validation: {positive_traces: ["tests/fixtures/tp-provider/411421-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/411421-negative-bomb.trace", "tests/fixtures/tp-provider/411421-negative-damage.trace", "tests/fixtures/tp-provider/411421-negative-loaded.trace", "tests/fixtures/tp-provider/411421-negative-actor-loss.trace"], device_cases: []},
  }],
  [411933, {
    detector_id: "death-sword-clean",
    status: "implemented", category: "boss-attempt", allow_on_load: false,
    predicate: "daE_VA_c/fpcNm_E_VT_e present edge; real arrow inventory deltas <=3; procHookshot* launch fails; ACTION_OPACI_DEATH_e=20 completes; damage/active Magic Armor fail",
    evidence: "native:boss-attempt:Death-Sword:daE_VA_c:mAction@0x131C:checkUpperItemActionBow:procHookshot",
    validation: {positive_traces: ["tests/fixtures/tp-provider/411933-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/411933-negative-limit.trace", "tests/fixtures/tp-provider/411933-negative-clawshot.trace", "tests/fixtures/tp-provider/411933-negative-armor.trace", "tests/fixtures/tp-provider/411933-negative-damage.trace", "tests/fixtures/tp-provider/411933-negative-loaded.trace", "tests/fixtures/tp-provider/411933-negative-actor-loss.trace"], device_cases: []},
  }],
  [412308, {
    detector_id: "blizzeta-clean-iron-ball",
    status: "implemented", category: "boss-attempt", allow_on_load: false,
    predicate: "daB_YO_c/fpcNm_B_YO_e present edge; PROC_IRON_BALL_THROW rising count <=13; ACTION_DEATH=9 completes; damage/Magic Armor fail",
    evidence: "native:boss-attempt:Blizzeta:daB_YO_c:mAction@0x0F70:PROC_IRON_BALL_THROW",
    validation: {positive_traces: ["tests/fixtures/tp-provider/412308-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/412308-negative-limit.trace", "tests/fixtures/tp-provider/412308-negative-armor.trace", "tests/fixtures/tp-provider/412308-negative-damage.trace", "tests/fixtures/tp-provider/412308-negative-loaded.trace", "tests/fixtures/tp-provider/412308-negative-actor-loss.trace"], device_cases: []},
  }],
  [416971, {
    detector_id: "slingshot-owned",
    state_bit: 0,
    status: "live-ready",
    category: "state",
    allow_on_load: true,
    allow_on_load_reason: "All persisted item-first bits prove prior acquisition.",
    predicate: "dComIfGs_isItemFirstBit(dItemNo_PACHINKO_e)",
    evidence: "native:item-first-bit:PACHINKO",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/416971-positive.trace"],
      negative_traces: ["tests/fixtures/tp-provider/416971-negative-title.trace"],
      device_cases: ["thor-title-mod-load"],
    },
  }],
  [417419, {
    detector_id: "ganondorf-finished",
    status: "implemented",
    category: "edge",
    allow_on_load: false,
    predicate: "daAlink_c::PROC_GANON_FINISH rising edge",
    evidence: "native:player-proc:GANON_FINISH",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/417419-positive.trace"],
      negative_traces: ["tests/fixtures/tp-provider/417419-negative.trace"],
      device_cases: [],
    },
  }],
  [419975, {
    detector_id: "all-bottles",
    state_bit: 1,
    status: "implemented",
    category: "aggregate",
    allow_on_load: true,
    allow_on_load_reason: "Four occupied persistent bottle slots prove collection.",
    predicate: "occupied bottle slots == dSv_player_item_c::BOTTLE_MAX",
    evidence: "native:bottle-slots:4-of-4",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/419975-positive.trace"],
      negative_traces: ["tests/fixtures/tp-provider/419975-negative.trace"],
      device_cases: [],
    },
  }],
  [419983, {
    detector_id: "balloon-score-61454",
    status: "implemented",
    category: "timed-score",
    allow_on_load: false,
    predicate: "dComIfGs_getBalloonScore() crosses 61454 during observed gameplay",
    evidence: "native:balloon-score:gte-61454-crossing",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/419983-positive.trace"],
      negative_traces: ["tests/fixtures/tp-provider/419983-negative-loaded.trace"],
      device_cases: [],
    },
  }],
  [421546, {
    detector_id: "ganondorf-duel-clean",
    status: "implemented",
    category: "attempt",
    allow_on_load: false,
    predicate: "Final Ganondorf duel completes without life loss or Magic Armor",
    evidence: "native:ganondorf-duel:no-life-loss:no-magic-armor",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/421546-positive.trace"],
      negative_traces: [
        "tests/fixtures/tp-provider/421546-negative-damage.trace",
        "tests/fixtures/tp-provider/421546-negative-armor.trace",
        "tests/fixtures/tp-provider/421546-negative-abandon.trace",
      ],
      device_cases: [],
    },
  }],
  [416987, persistent(
    "faron-light-restored",
    2,
    "dComIfGs_isDarkClearLV(0)",
    "native:save:dark-clear:0",
    ["tests/fixtures/tp-provider/dungeon-chests-positive.trace"],
    ["tests/fixtures/tp-provider/dungeon-chests-negative.trace"],
  )],
  [417401, persistent(
    "forest-fused-shadow",
    3,
    "dComIfGs_isCollectCrystal(0)",
    "native:save:fused-shadow:0",
  )],
  [417402, persistent(
    "eldin-light-restored",
    4,
    "dComIfGs_isDarkClearLV(1)",
    "native:save:dark-clear:1",
  )],
  [417403, persistent(
    "goron-fused-shadow",
    5,
    "dComIfGs_isCollectCrystal(1)",
    "native:save:fused-shadow:1",
  )],
  [417404, persistent(
    "lanayru-light-restored",
    6,
    "dComIfGs_isDarkClearLV(2)",
    "native:save:dark-clear:2",
  )],
  [417405, persistent(
    "lakebed-fused-shadow",
    7,
    "dComIfGs_isCollectCrystal(2)",
    "native:save:fused-shadow:2",
  )],
  [417409, persistent(
    "arbiter-mirror-shard",
    8,
    "dComIfGs_isCollectMirror(0)",
    "native:save:mirror-shard:0",
  )],
  [417412, persistent(
    "snowpeak-mirror-shard",
    9,
    "dComIfGs_isCollectMirror(1)",
    "native:save:mirror-shard:1",
  )],
  [417413, persistent(
    "time-mirror-shard",
    10,
    "dComIfGs_isCollectMirror(2)",
    "native:save:mirror-shard:2",
  )],
  [417417, persistent(
    "sky-mirror-shard",
    11,
    "dComIfGs_isCollectMirror(3)",
    "native:save:mirror-shard:3",
  )],
  [419974, persistent(
    "all-hidden-skills",
    12,
    "event bits F_0338 through F_0344 are all set",
    "native:save:hidden-skills:7-of-7",
    "aggregate",
  )],
  [419976, persistent(
    "all-hearts",
    13,
    "dComIfGs_getMaxLife() >= 100",
    "native:save:max-life:100",
    "aggregate",
  )],
  [419998, persistent(
    "all-bomb-bags",
    14,
    "occupied bomb bag slots == dSv_player_item_c::BOMB_BAG_MAX",
    "native:save:bomb-bags:3-of-3",
    "aggregate",
  )],
  [420001, persistent(
    "magic-armor-owned",
    15,
    "dComIfGs_isItemFirstBit(dItemNo_ARMOR_e)",
    "native:item-first-bit:ARMOR",
  )],
  [421913, persistent(
    "all-fish-registered",
    16,
    "dComIfGs_getFishNum(0..5) are all nonzero",
    "native:save:fish-journal:6-of-6",
    "aggregate",
  )],
  [422671, persistent(
    "master-sword-owned",
    17,
    "dComIfGs_isCollectSword(COLLECT_MASTER_SWORD)",
    "native:save:master-sword",
  )],
  [417406, persistent(
    "returned-to-zelda",
    18,
    "event bit F_0250 is set",
    "native:event-bit:F_0250",
  )],
  [417415, persistent(
    "shad-mystery-solved",
    19,
    "event bit F_0302 is set",
    "native:event-bit:F_0302",
  )],
  [417541, persistent(
    "all-bugs-delivered",
    20,
    "event bit F_0379 is set",
    "native:event-bit:F_0379",
    "aggregate",
  )],
  [417542, persistent(
    "jovani-cured",
    21,
    "Poe count >= 60 and event bit F_0390 is set",
    "native:save:poes-60:event-bit:F_0390",
    "aggregate",
  )],
  [419995, persistent(
    "hylian-shield-owned",
    22,
    "dComIfGs_isItemFirstBit(dItemNo_HYLIA_SHIELD_e)",
    "native:item-first-bit:HYLIAN_SHIELD",
  )],
  [419996, persistent(
    "hawkeye-owned",
    23,
    "dComIfGs_isItemFirstBit(dItemNo_HAWK_EYE_e)",
    "native:item-first-bit:HAWK_EYE",
  )],
  [419999, persistent(
    "star-game-two-complete",
    24,
    "event bit F_0293 is set and arrow capacity >= 100",
    "native:event-bit:F_0293:arrow-max:100",
    "aggregate",
  )],
  [420000, persistent(
    "malo-mart-takeover",
    25,
    "event bit F_0281 is set",
    "native:event-bit:F_0281",
  )],
  [420008, persistent(
    "three-heart-goron-mines",
    26,
    "M_031 and max life == 15 and no Magic Armor and bottles <= 1",
    "native:clear:M_031:max-life:15:no-armor:bottles-lte-1",
    "aggregate",
  )],
  [420009, persistent(
    "three-heart-lakebed-temple",
    27,
    "M_045 and max life == 15 and no Magic Armor and bottles <= 1",
    "native:clear:M_045:max-life:15:no-armor:bottles-lte-1",
    "aggregate",
  )],
  [420010, persistent(
    "three-heart-arbiters-grounds",
    28,
    "F_0265 and max life == 15 and no Magic Armor and bottles <= 1",
    "native:clear:F_0265:max-life:15:no-armor:bottles-lte-1",
    "aggregate",
  )],
  [420011, persistent(
    "three-heart-snowpeak-ruins",
    29,
    "F_0266 and max life == 15 and no Magic Armor and bottles <= 1",
    "native:clear:F_0266:max-life:15:no-armor:bottles-lte-1",
    "aggregate",
  )],
  [420012, persistent(
    "three-heart-temple-of-time",
    30,
    "F_0267 and max life == 15 and no Magic Armor and bottles <= 1",
    "native:clear:F_0267:max-life:15:no-armor:bottles-lte-1",
    "aggregate",
  )],
  [420013, persistent(
    "three-heart-city-in-the-sky",
    31,
    "F_0268 and max life == 15 and no Magic Armor and bottles <= 1",
    "native:clear:F_0268:max-life:15:no-armor:bottles-lte-1",
    "aggregate",
  )],
  [417410, persistent(
    "coral-earring-owned",
    32,
    "dComIfGs_isItemFirstBit(dItemNo_ZORAS_JEWEL_e)",
    "native:item-first-bit:ZORAS_JEWEL",
  )],
  [417414, persistent(
    "ilia-memory-restored",
    33,
    "event bit F_288 is set",
    "native:event-bit:F_288",
  )],
  [417416, persistent(
    "city-in-the-sky-entered",
    34,
    "event bit F_0510 is set",
    "native:event-bit:F_0510",
  )],
  [417418, persistent(
    "palace-of-twilight-cleared",
    35,
    "event bit F_0570 is set",
    "native:event-bit:F_0570",
  )],
  [419981, persistent(
    "rollgoal-eight",
    36,
    "event register KORO2_LEVEL >= 8",
    "native:event-register:KORO2_LEVEL:gte-8",
    "aggregate",
  )],
  [419984, persistent(
    "yeta-heart-piece",
    37,
    "event bit F_0481 is set",
    "native:event-bit:F_0481",
  )],
  [420014, persistent(
    "three-heart-palace-of-twilight",
    38,
    "F_0570 and max life == 15 and no Magic Armor and bottles <= 1",
    "native:clear:F_0570:max-life:15:no-armor:bottles-lte-1",
    "aggregate",
  )],
  [422641, persistent(
    "talked-to-epona",
    39,
    "event bit F_0777 is set",
    "native:event-bit:F_0777",
  )],
  [422672, persistent(
    "colin-rescued",
    40,
    "event bit M_024 is set",
    "native:event-bit:M_024",
  )],
  [420006, persistent(
    "kitty-game-cleared",
    41,
    "event bit F_0749 is set",
    "native:event-bit:F_0749",
  )],
  [398928, persistent(
    "first-zelda-meeting",
    42,
    "event bit M_012 is set",
    "native:event-bit:M_012",
  )],
  [417411, persistent(
    "reekfish-trail-complete",
    43,
    "event bit F_0307 is set",
    "native:event-bit:F_0307",
  )],
  [417489, persistent(
    "cave-of-ordeals-floor-10",
    44,
    "event bit F_0501 is set",
    "native:event-bit:F_0501",
  )],
  [417490, persistent(
    "cave-of-ordeals-floor-20",
    45,
    "event bit F_0502 is set",
    "native:event-bit:F_0502",
  )],
  [417491, persistent(
    "cave-of-ordeals-floor-30",
    46,
    "event bit F_0503 is set",
    "native:event-bit:F_0503",
  )],
  [417492, persistent(
    "cave-of-ordeals-floor-40",
    47,
    "event bit F_0504 is set",
    "native:event-bit:F_0504",
  )],
  [417493, persistent(
    "cave-of-ordeals-floor-50",
    48,
    "event bit F_0505 is set",
    "native:event-bit:F_0505",
  )],
  [417494, persistent(
    "cave-of-ordeals-floor-50-restricted",
    49,
    "F_0505 and max life == 15 and bottles <= 1",
    "native:event-bit:F_0505:max-life:15:bottles-lte-1",
    "aggregate",
  )],
  [420004, persistent(
    "sinking-lure-caught",
    50,
    "event bit F_0466 is set",
    "native:event-bit:F_0466",
  )],
  [422640, persistent(
    "goats-stopped-twice",
    51,
    "event bits 178 and F_0587 are set",
    "native:event-bits:178:F_0587",
    "aggregate",
  )],
  [419986, persistent(
    "hanch-stung",
    52,
    "event bit F_0074 is set",
    "native:event-bit:F_0074",
  )],
  [419987, persistent(
    "jaggle-annoyed",
    53,
    "event bit F_0075 is set",
    "native:event-bit:F_0075",
  )],
  [420007, persistent(
    "hyrule-castle-treasure-room",
    54,
    "LV9 save-table tbox IDs encoded from HC area flags 0x0020,0x0010,0x0008,0x0004,0x0180,0x0140,0x0120,0x0108,0x0104,0x0102,0x0101,0x0280,0x0708 are all set",
    "native:save-table:LV9:tbox:HC-treasure-room:13-of-13",
    "aggregate",
    ["tests/fixtures/tp-provider/420007-positive.trace"],
    ["tests/fixtures/tp-provider/420007-negative.trace"],
  )],
  [398935, persistent(
    "goron-mines-treasure", 55,
    "all LV2 Tbox IDs [30,28,27,26,25,24,21,20,17,16,15,14,13,12,11,9,6] are saved",
    "native:save-table:LV2:tbox:30,28,27,26,25,24,21,20,17,16,15,14,13,12,11,9,6:17-of-17",
  )],
  [411051, persistent(
    "forest-temple-treasure", 56,
    "all LV1 Tbox IDs [31,26,25,24,20,19,9,7,4,2,1,39,38,37] are saved",
    "native:save-table:LV1:tbox:31,26,25,24,20,19,9,7,4,2,1,39,38,37:14-of-14",
  )],
  [411606, persistent(
    "lakebed-temple-treasure", 57,
    "all LV3 Tbox IDs [30,29,28,27,25,24,21,20,19,18,17,16,15,14,13,12,11,10,8,7,6,5,3,2,1,0] are saved",
    "native:save-table:LV3:tbox:30,29,28,27,25,24,21,20,19,18,17,16,15,14,13,12,11,10,8,7,6,5,3,2,1,0:26-of-26",
  )],
  [411935, persistent(
    "arbiters-grounds-treasure", 58,
    "all LV4 Tbox IDs [30,29,28,27,26,25,24,23,21,20,19,18,17,16,11,6,5,4,3] are saved",
    "native:save-table:LV4:tbox:30,29,28,27,26,25,24,23,21,20,19,18,17,16,11,6,5,4,3:19-of-19",
  )],
  [412027, persistent(
    "snowpeak-ruins-treasure", 59,
    "all LV5 Tbox IDs [25,23,22,21,20,19,18,15,14,13,11,10,7,6,3,2,1] are saved",
    "native:save-table:LV5:tbox:25,23,22,21,20,19,18,15,14,13,11,10,7,6,3,2,1:17-of-17",
  )],
  [412761, persistent(
    "temple-of-time-treasure", 60,
    "all LV6 Tbox IDs [12,9,8,6,5,4,2,1,0,48,47,46,45,44,43,41] are saved",
    "native:save-table:LV6:tbox:12,9,8,6,5,4,2,1,0,48,47,46,45,44,43,41:16-of-16",
  )],
  [413253, persistent(
    "city-in-the-sky-treasure", 61,
    "all LV7 Tbox IDs [27,26,25,24,23,22,21,20,19,18,17,15,14,13,12,11,9,7,6,5,4,3,2,0] are saved",
    "native:save-table:LV7:tbox:27,26,25,24,23,22,21,20,19,18,17,15,14,13,12,11,9,7,6,5,4,3,2,0:24-of-24",
  )],
  [413436, persistent(
    "palace-of-twilight-treasure", 62,
    "all LV8 Tbox IDs [30,29,28,27,26,25,24,23,22,7,6,5,4,3,0,36,33] are saved",
    "native:save-table:LV8:tbox:30,29,28,27,26,25,24,23,22,7,6,5,4,3,0,36,33:17-of-17",
  )],
  [413726, persistent(
    "hyrule-castle-treasure", 63,
    "all LV9 Tbox IDs [30,29,28,27,26,25,23,22,21,19,18,17,16,15,13,11,9,8,7,5,4,2,1,0,35,34,33] are saved",
    "native:save-table:LV9:tbox:30,29,28,27,26,25,23,22,21,19,18,17,16,15,13,11,9,8,7,5,4,2,1,0,35,34,33:27-of-27",
  )],
  [421917, {
    detector_id: "record-bass",
    status: "implemented",
    category: "edge",
    allow_on_load: false,
    predicate: "Hena + fish catch flow edge + mKind2=Bass + field_0x14c0 record flag",
    evidence: "native:fishing-record:Hena:kind=Bass:flow-edge",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/421917-positive.trace"],
      negative_traces: ["tests/fixtures/tp-provider/421917-negative.trace"],
      device_cases: [],
    },
  }],
  [421918, {
    detector_id: "record-catfish",
    status: "implemented",
    category: "edge",
    allow_on_load: false,
    predicate: "Hena + fish catch flow edge + mKind2=Catfish + field_0x14c0 record flag",
    evidence: "native:fishing-record:Hena:kind=Catfish:flow-edge",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/421918-positive.trace"],
      negative_traces: ["tests/fixtures/tp-provider/421918-negative.trace"],
      device_cases: [],
    },
  }],
  [421919, {
    detector_id: "record-pike",
    status: "implemented",
    category: "edge",
    allow_on_load: false,
    predicate: "Hena + fish catch flow edge + mKind2=Pike + field_0x14c0 record flag",
    evidence: "native:fishing-record:Hena:kind=Pike:flow-edge",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/421919-positive.trace"],
      negative_traces: ["tests/fixtures/tp-provider/421919-negative.trace"],
      device_cases: [],
    },
  }],
  [421920, {
    detector_id: "record-loach",
    status: "implemented",
    category: "edge",
    allow_on_load: false,
    predicate: "Hena + fish catch flow edge + mKind2=Loach + field_0x14c0 record flag",
    evidence: "native:fishing-record:Hena:kind=Loach:flow-edge",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/421920-positive.trace"],
      negative_traces: ["tests/fixtures/tp-provider/421920-negative.trace"],
      device_cases: [],
    },
  }],
  [422209, {
    detector_id: "loach-released",
    status: "implemented",
    category: "edge",
    allow_on_load: false,
    predicate: "Hena + Loach catch flow edge followed by msg_flow_state 1->2 with cursor != 0",
    evidence: "native:fishing-release:Hena:kind=Loach:cursor-nonzero",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/422209-positive.trace"],
      negative_traces: ["tests/fixtures/tp-provider/422209-negative.trace"],
      device_cases: [],
    },
  }],
  [422210, {
    detector_id: "lure-heart",
    status: "implemented",
    category: "edge",
    allow_on_load: false,
    predicate: "Hena + rising ACTION_LURE_HEART edge (source lure_heart flow is 0x2DB)",
    evidence: "native:fishing-action:ACTION_LURE_HEART:Hena:source-flow=0x2DB",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/422210-positive.trace"],
      negative_traces: ["tests/fixtures/tp-provider/422210-negative.trace"],
      device_cases: [],
    },
  }],
  [422669, {
    detector_id: "second-boot",
    status: "implemented",
    category: "edge",
    allow_on_load: false,
    predicate: "second MG_CATCH_BT edge in current provider runtime session",
    evidence: "native:fishing-catch:MG_CATCH_BT:count=2:session",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/422669-positive.trace"],
      negative_traces: ["tests/fixtures/tp-provider/422669-negative.trace"],
      device_cases: [],
    },
  }],
  [413344, {detector_id: "temple-of-treasures", state_bit: 71, status: "implemented", category: "aggregate", allow_on_load: true, allow_on_load_reason: "LV6 save isTbox flags for Tbox IDs 45,46,47,48 prove all four red rupees.", predicate: "D_MN06:TRES:red-rupee:tbox:45,46,47,48 all dComIfGs_isTbox true", evidence: "native:LV6:isTbox:D_MN06:TRES:red-rupee:tbox:45,46,47,48", validation: {positive_traces: ["tests/fixtures/tp-provider/413344-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/413344-negative.trace"], device_cases: []}}],
  [417540, {
    detector_id: "lost-post-everywhere",
    status: "implemented",
    category: "event",
    allow_on_load: false,
    predicate: "six type-2 Postman talk resets match the exact stage, room, and flow keys",
    evidence: "native:dEvt_control_c::reset:request-actor:daNpc_Post_c:getType=2:getFlowNodeNo",
    validation: {
      positive_traces: ["tests/fixtures/tp-provider/417540-positive.trace"],
      negative_traces: ["tests/fixtures/tp-provider/417540-negative.trace"],
      device_cases: [],
    },
  }],
  [417407, {detector_id: "pretty-good", status: "implemented", category: "attempt", allow_on_load: false, predicate: "F_SP128 room0 layer0 E_RD encounter; rising switch 0xE0 after silent clear", evidence: "native:F_SP128:room=0:layer=0:E_RD:20:ALLdie:param=0xffffe0ff:switch=0xE0", validation: {positive_traces: ["tests/fixtures/tp-provider/417407-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/417407-negative.trace"], device_cases: ["host-fixture"]}}],
  [411907, {detector_id: "morpheel-switch", status: "implemented", category: "edge", allow_on_load: false, predicate: "D_MN01A B_OB core mode != 0 action 0; false-to-true OneZoneSwitch(4)", evidence: "native:D_MN01A:B_OB:mCoreBattleMode@0x474C:mAction@0x4752:OneZoneSwitch=4", validation: {positive_traces: ["tests/fixtures/tp-provider/411907-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/411907-negative.trace"], device_cases: []}}],
  [422650, {detector_id: "cuccos", status: "implemented", category: "edge", allow_on_load: false, predicate: "RACA TYPE_0 present; false-to-true temp bit 72", evidence: "native:fpcNm_NPC_RACA_e:param=TYPE_0:dSv_event_tmp_flag_c:T_0072=0x0840", validation: {positive_traces: ["tests/fixtures/tp-provider/422650-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/422650-negative.trace"], device_cases: []}}],
  [420681, {detector_id: "sumo-bo", status: "implemented", category: "attempt", allow_on_load: false, predicate: "second Bo match: type 0, F_0231 set and F_0471 clear; typed PROC_SUMOU_WIN_LOSE mProcVar2.field_0x300c != 0; grab 0x15 fails", evidence: "native:daAlink_c:PROC_SUMOU_WIN_LOSE:mProcVar2.field_0x300c!=0:mCargoCarryAcKeep:getWrestlerType=0:event:F_0231+F_0471(clear):mProcVar3.field_0x300e=0x15", validation: {positive_traces: ["tests/fixtures/tp-provider/420681-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/420681-negative.trace"], device_cases: []}}],
  [420683, {detector_id: "sumo-goron", status: "implemented", category: "attempt", allow_on_load: false, predicate: "Gor Coron match: type nonzero and M_029 clear; typed PROC_SUMOU_WIN_LOSE mProcVar2.field_0x300c != 0; grab 0x15 fails", evidence: "native:daAlink_c:PROC_SUMOU_WIN_LOSE:mProcVar2.field_0x300c!=0:mCargoCarryAcKeep:getWrestlerType!=0:event:M_029(clear):mProcVar3.field_0x300e=0x15", validation: {positive_traces: ["tests/fixtures/tp-provider/420683-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/420683-negative.trace"], device_cases: []}}],
  [420685, {detector_id: "bridge-bulblin", status: "implemented", category: "attempt", allow_on_load: false, predicate: "F_SP123 E_WB ACT_B_IKKI2; Link z < -14500 fails; fresh ACT_B_IKKI2 to ACT_B_IKKI2_END edge completes", evidence: "native:F_SP123:E_WB:ACT_B_IKKI2:d_a_e_wb.cpp:3902:Link.current.pos.z<-14500:edge:ACT_B_IKKI2->ACT_B_IKKI2_END", validation: {positive_traces: ["tests/fixtures/tp-provider/420685-positive.trace"], negative_traces: ["tests/fixtures/tp-provider/420685-negative.trace"], device_cases: []}}],
]);
for (const achievementId of [
  398935, 411051, 411606, 411935, 412027,
  412761, 413253, 413436, 413726,
]) {
  initial.get(achievementId).validation = {
    positive_traces: ["tests/fixtures/tp-provider/dungeon-chests-positive.trace"],
    negative_traces: ["tests/fixtures/tp-provider/dungeon-chests-negative.trace"],
    device_cases: [],
  };
}

if (!fs.existsSync(catalogPath)) {
  throw new Error("generated Game 3934 catalog is missing");
}
const catalog = JSON.parse(fs.readFileSync(catalogPath, "utf8"));
const achievements = catalog.sets
  .filter((set) => set.set_type === "core")
  .flatMap((set) => set.achievements);
const existing = fs.existsSync(outputPath)
  ? JSON.parse(fs.readFileSync(outputPath, "utf8")).mappings
  : [];
const previous = new Map(existing.map((mapping) => [
  mapping.achievement_id,
  mapping,
]));

const mappings = achievements
  .map((achievement) => {
    const old = previous.get(achievement.achievement_id);
    const seed = initial.get(achievement.achievement_id);
    const mapping = old && seed &&
        (seed.detector_id === "hyrule-castle-treasure-room" ||
         seed.detector_id === "fire-and-flame")
      ? {...old, ...seed}
      : old?.status === "unmapped" && seed
      ? {...old, ...seed}
      : old
        ? {...seed, ...old}
        : seed ?? {
      detector_id: null,
      status: "unmapped",
      category: null,
      allow_on_load: false,
      predicate: null,
      evidence: null,
      validation: {
        positive_traces: [],
        negative_traces: [],
        device_cases: [],
      },
    };
    const definitionChanged = old &&
      old.expected_definition_sha256 !== achievement.definition_sha256 &&
      old.status !== "unmapped";
    const result = {
      schema: 1,
      ...mapping,
      achievement_id: achievement.achievement_id,
      title: achievement.title,
      description: achievement.description,
      expected_definition_sha256: achievement.definition_sha256,
      mapping_revision: achievement.definition.replace(/^md5:/, ""),
      ...(definitionChanged ? {
        status: "blocked",
        blocker: "server-definition-changed",
      } : {}),
      activation: {
        game_id: 3934,
        game_hashes: ["0d02d0c796d09d6df9109ffba0dca877"],
      },
    };
    if (!definitionChanged &&
        (result.status === "implemented" || result.status === "live-ready")) {
      result.status = "live-ready";
      result.validation.device_cases = [providerLoadSmokeCase];
    }
    return result;
  })
  .sort((a, b) => a.achievement_id - b.achievement_id);

fs.writeFileSync(
  outputPath,
  `${JSON.stringify({
    schema: 1,
    game_id: 3934,
    console_id: 16,
    mappings,
  }, null, 2)}\n`,
);
fs.writeFileSync(registryPath, renderMappingRegistry({mappings}));
console.log(`TP mappings synchronized: ${mappings.length}`);
