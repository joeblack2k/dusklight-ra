#!/usr/bin/env node

import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import {
  outputPath as registryPath,
  renderMappingRegistry,
  traceOutputPath,
  renderValidationTraces,
} from "./tp-mapping-registry.mjs";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const requireFull = process.argv.includes("--require-full");
const catalog = JSON.parse(fs.readFileSync(
  path.join(root, "generated", "ra-game-3934.json"),
  "utf8",
));
const source = JSON.parse(fs.readFileSync(
  path.join(
    root,
    "src",
    "ra-integration",
    "mods",
    "tp_gz2e01_ra",
    "mappings.json",
  ),
  "utf8",
));
const fail = (message) => {
  console.error(`mapping coverage: ${message}`);
  process.exitCode = 1;
};
const achievements = catalog.sets
  .filter((set) => set.set_type === "core")
  .flatMap((set) => set.achievements);
const catalogById = new Map(achievements.map((item) => [
  item.achievement_id,
  item,
]));
const mappingById = new Map();
const stateBits = new Map();
const eventDetectors = new Map([
  [411048, "ook-clean-boomerang"],
  [411131, "dangoro-clean-grabs"],
  [411421, "deku-toad-no-bombs"],
  [411933, "death-sword-clean"],
  [412308, "blizzeta-clean-iron-ball"],
  [398932, "diababa-no-spit-no-damage"],
  [411197, "fyrus-heavy-boots"],
  [411771, "morpheel-no-damage"],
  [413260, "argorok-no-damage-no-armor"],
  [413440, "zant-all-forms-clean"],
  [413441, "zant-mortal-draw-boots"],
  [413712, "hyrule-castle-bulblin-boots"],
  [414840, "puppet-zelda-empty-bottle"],
  [414841, "dark-rider-60s"],
  [414865, "beast-ganon-no-wolf"],
  [412791, "armogohma-eye-smash"],
  [417419, "ganondorf-finished"],
  [417530, "ganondorf-fishing-distraction"],
  [417540, "lost-post-everywhere"],
  [419980, "rapid-ride-score-25"],
  [419983, "balloon-score-61454"],
  [419990, "trill-guest-dismissed"],
  [420682, "rolling-gorons-seven"],
  [420684, "fyrus-three-arrows"],
  [420686, "wagon-clean-route"],
  [420687, "skull-kid-puppets-100"],
  [420688, "stone-puzzle-12"],
  [420689, "fortress-bulblin-clean"],
  [421546, "ganondorf-duel-clean"],
  [421547, "aeralfos-city-clean"],
  [421645, "skull-kid-first-220s"],
  [421793, "skull-kid-second-230s"],
  [422212, "catch-skullfish"],
  [422648, "goat-herding-under-one-minute"],
  [422668, "catch-bombfish"],
  [422670, "catch-rupee-bag"],
  [422674, "catch-empty-can"],
  [422675, "catch-twig"],
  [422676, "catch-wheel"],
  [421917, "record-bass"],
  [411907, "morpheel-switch"],
  [417407, "pretty-good"],
  [422650, "cuccos"],
  [421918, "record-catfish"],
  [421919, "record-pike"],
  [421920, "record-loach"],
  [422209, "loach-released"],
  [422210, "lure-heart"],
  [422669, "second-boot"],
  [419977, "epona-tamed"],
  [419979, "halo-complete"],
  [419997, "puppy-fetch-both"],
  [419985, "hero-of-puppies"],
  [419988, "matter-mcfly-chicken"],
  [413342, "barnes-water-drop"],
  [420005, "golden-cucco-message"],
  [422705, "hena-ejection"],
  [420681, "sumo-bo"],
  [420683, "sumo-goron"],
  [420685, "bridge-bulblin"],
  [420015, "heart-of-gold"],
  [420690, "power-of-gold"],
  [419991, "trill-nestegg"],
  [419992, "trill-one-rupee"],
  [419993, "trill-peace"],
  [449436, "pumpkin-regrown"],
  [411947, "stallord-clean"],
  [412026, "darkhammer-clean"],
  [412759, "temple-of-time-darknut-clean"],
  [412792, "armogohma-clean"],
  [413435, "phantom-zant-clean"],
  [417742, "fire-and-flame"],
  [419978, "fortress-key"],
  [419982, "flight-by-fowl"],
  [420002, "iza-paid"],
  [398931, "ghost-rats"],
  [420679, "timed-bulblin"],
  [420680, "bridge-duel"],
]);
for (const mapping of source.mappings) {
  if (mappingById.has(mapping.achievement_id))
    fail(`duplicate achievement ${mapping.achievement_id}`);
  mappingById.set(mapping.achievement_id, mapping);
  const achievement = catalogById.get(mapping.achievement_id);
  if (!achievement) {
    fail(`unknown achievement ${mapping.achievement_id}`);
    continue;
  }
  if (mapping.expected_definition_sha256 !==
      achievement.definition_sha256) {
    fail(`definition mismatch ${mapping.achievement_id}`);
  }
  if (mapping.mapping_revision !==
      achievement.definition.replace(/^md5:/, "")) {
    fail(`revision mismatch ${mapping.achievement_id}`);
  }
  if (!["unmapped", "implemented", "live-ready", "blocked"]
      .includes(mapping.status)) {
    fail(`invalid status ${mapping.achievement_id}`);
  }
  if (mapping.allow_on_load &&
      (!["state", "aggregate"].includes(mapping.category) ||
       !mapping.allow_on_load_reason)) {
    fail(`unsafe allow_on_load ${mapping.achievement_id}`);
  }
  if (mapping.status === "implemented" ||
      mapping.status === "live-ready") {
    if (!mapping.detector_id || !mapping.category ||
        !mapping.predicate || !mapping.evidence) {
      fail(`incomplete detector ${mapping.achievement_id}`);
    }
    const validation = mapping.validation ?? {};
    if (!validation.positive_traces?.length ||
        !validation.negative_traces?.length) {
      fail(`missing trace ${mapping.achievement_id}`);
    }
    for (const trace of [
      ...(validation.positive_traces ?? []),
      ...(validation.negative_traces ?? []),
    ]) {
      if (!fs.existsSync(path.join(root, trace)))
        fail(`missing trace file ${trace}`);
    }
    if (mapping.status === "live-ready" &&
        !validation.device_cases?.length) {
      fail(`missing device case ${mapping.achievement_id}`);
    }
    if (["state", "aggregate"].includes(mapping.category)) {
      if (!Number.isInteger(mapping.state_bit) ||
          mapping.state_bit < 0 || mapping.state_bit > 127) {
        fail(`invalid state bit ${mapping.achievement_id}`);
      } else if (stateBits.has(mapping.state_bit)) {
        fail(
          `duplicate state bit ${mapping.state_bit}: ` +
          `${stateBits.get(mapping.state_bit)},${mapping.achievement_id}`,
        );
      } else {
        stateBits.set(mapping.state_bit, mapping.achievement_id);
      }
    } else if (mapping.detector_id !==
               eventDetectors.get(mapping.achievement_id)) {
      fail(`unexpected event detector ${mapping.achievement_id}`);
    }
  }
}

for (const id of catalogById.keys()) {
  if (!mappingById.has(id))
    fail(`missing achievement ${id}`);
}
if (mappingById.size !== catalogById.size)
  fail(`count ${mappingById.size}/${catalogById.size}`);

const implemented = source.mappings.filter((item) =>
  item.status === "implemented").length;
const liveReady = source.mappings.filter((item) =>
  item.status === "live-ready").length;
const blocked = source.mappings.filter((item) =>
  item.status === "blocked").length;
const unmapped = source.mappings.filter((item) =>
  item.status === "unmapped").length;
if (requireFull && (unmapped !== 0 || implemented !== 0 || blocked !== 0))
  fail("full coverage requires every mapping to be live-ready");

const expectedRegistry = renderMappingRegistry(source);
const actualRegistry = fs.existsSync(registryPath)
  ? fs.readFileSync(registryPath, "utf8")
  : "";
if (actualRegistry !== expectedRegistry)
  fail("provider mapping registry is stale");
const expectedTraces = renderValidationTraces(source);
const actualTraces = fs.existsSync(traceOutputPath)
  ? fs.readFileSync(traceOutputPath, "utf8")
  : "";
if (actualTraces !== expectedTraces)
  fail("provider validation traces are stale");

if (!process.exitCode) {
  console.log(
    `mapping coverage: server=${catalogById.size} ` +
    `implemented=${implemented} live-ready=${liveReady} ` +
    `blocked=${blocked} unmapped=${unmapped}`,
  );
}
