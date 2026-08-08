#include "provider_core.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

using namespace dusk::ra::tp;

static void check(bool value, const char* what) {
  if (!value) {
    std::cerr << what << "\n";
    std::exit(1);
  }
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

int main() {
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
  return 0;
}
