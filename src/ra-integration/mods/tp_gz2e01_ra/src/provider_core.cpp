#include "provider_core.hpp"
#include "../../ra_core/src/sha256.hpp"

#include <utility>

namespace dusk::ra::tp {

ProviderCore::ProviderCore(std::string game_hash, std::string provider_version,
                           EdgeRule edge, StateRule state, AttemptRule attempt)
    : game_hash_(std::move(game_hash)), provider_version_(std::move(provider_version)),
      edge_(std::move(edge)), state_(std::move(state)), attempt_(std::move(attempt)) {
  if (game_hash_.empty() || provider_version_.empty() || !valid_text(game_hash_) ||
      !valid_text(provider_version_) || !valid_text(edge_.fact_id) || !valid_text(edge_.edge) ||
      !valid_text(state_.fact_id) || !valid_text(state_.state) ||
      !valid_text(attempt_.fact_id) || !valid_text(attempt_.attempt_id) ||
      edge_.fact_id.empty() != edge_.edge.empty() ||
      (state_.enabled && (state_.fact_id.empty() || state_.state.empty())) ||
      (!state_.enabled && state_.allow_on_load) ||
      attempt_.fact_id.empty() != attempt_.attempt_id.empty())
    fail();
}

bool ProviderCore::enqueue(Event event) {
  if (failed_ || event.sequence != next_sequence_ || event.generation != generation_ ||
      queue_.size() == kMaxQueuedEvents || event.value.empty() || !valid_text(event.value)) {
    fail();
    return false;
  }
  ++next_sequence_;
  queue_.push_back(event);
  return true;
}

bool ProviderCore::valid_text(std::string_view evidence) const noexcept {
  if (evidence.size() > kMaxEvidenceBytes) return false;
  for (unsigned char c : evidence)
    if (c < 0x20 || c > 0x7e) return false;
  return true;
}

void ProviderCore::emit(std::string_view fact_id, std::string_view evidence,
                        std::string_view attempt_id) {
  if (fact_id.empty() || !valid_text(evidence) || !valid_text(fact_id) ||
      !valid_text(attempt_id)) {
    failed_ = true;
    return;
  }
  std::string input;
  auto field = [&input](std::string_view value) {
    std::uint64_t length = value.size();
    for (int shift = 56; shift >= 0; shift -= 8)
      input.push_back(static_cast<char>(length >> shift));
    input.append(value);
  };
  // Fingerprint framing is eight-byte big-endian length followed by each field.
  field(game_hash_);
  field(provider_version_);
  field(fact_id);
  field(evidence);
  field(attempt_id);
  const auto fingerprint = dusk::ra::core::sha256(input.data(), input.size());
  const std::string key(reinterpret_cast<const char*>(fingerprint.data()), fingerprint.size());
  if (!fingerprints_.insert(key).second) return;
  facts_.push_back({std::string(fact_id), std::string(evidence), fingerprint});
}

bool ProviderCore::update(const Snapshot& snapshot) {
  if (failed_ || snapshot.generation != generation_ || !valid_text(snapshot.state) ||
      !valid_text(snapshot.attempt_id) || !valid_text(snapshot.evidence)) {
    fail();
    return false;
  }
  const std::size_t fact_count = facts_.size();
  auto abort = [this, fact_count]() {
    while (facts_.size() > fact_count) {
      const auto& fact = facts_.back();
      fingerprints_.erase(std::string(reinterpret_cast<const char*>(fact.fingerprint.data()),
                                      fact.fingerprint.size()));
      facts_.pop_back();
    }
    fail();
    return false;
  };
  if (snapshot.save_loaded) {
    queue_.clear();
    attempt_active_ = false;
    attempt_abandoned_ = true;
    edge_seen_ = false;
    if (state_.enabled && state_.allow_on_load && snapshot.state == state_.state)
      emit(state_.fact_id, snapshot.evidence, "");
    return failed_ ? abort() : true;
  }
  while (!queue_.empty()) {
    const Event event = std::move(queue_.front());
    queue_.pop_front();
    if (event.generation != generation_) return abort();
    switch (event.kind) {
    case EventKind::Edge:
      if (edge_.fact_id.empty() || event.value != edge_.edge) return abort();
      edge_seen_ = true;
      break;
    case EventKind::AttemptBegin:
      if (attempt_.fact_id.empty() || attempt_active_ ||
          event.value != attempt_.attempt_id)
        return abort();
      attempt_active_ = true;
      attempt_abandoned_ = false;
      break;
    case EventKind::AttemptComplete:
      if (attempt_.fact_id.empty() || !attempt_active_ || attempt_abandoned_ ||
          event.value != attempt_.attempt_id ||
          snapshot.attempt_id != attempt_.attempt_id)
        return abort();
      emit(attempt_.fact_id, snapshot.evidence, snapshot.attempt_id);
      attempt_active_ = false;
      break;
    case EventKind::AttemptFail:
      if (attempt_.fact_id.empty() || !attempt_active_ ||
          event.value != attempt_.attempt_id ||
          snapshot.attempt_id != attempt_.attempt_id)
        return abort();
      attempt_active_ = false;
      attempt_abandoned_ = true;
      break;
    }
  }
  if (failed_) return abort();
  if (edge_seen_) {
    emit(edge_.fact_id, snapshot.evidence, "");
    edge_seen_ = false;
  }
  if (state_.enabled && snapshot.state == state_.state)
    emit(state_.fact_id, snapshot.evidence, "");
  return !failed_;
}

bool ProviderCore::reset_generation(std::uint64_t generation) {
  if (failed_ || generation <= generation_) {
    fail();
    return false;
  }
  generation_ = generation;
  queue_.clear();
  attempt_active_ = false;
  attempt_abandoned_ = true;
  edge_seen_ = false;
  next_sequence_ = 1;
  facts_.clear();
  fingerprints_.clear();
  return true;
}

std::vector<Fact> ProviderCore::drain_facts() {
  std::vector<Fact> result;
  result.swap(facts_);
  return result;
}

}  // namespace dusk::ra::tp
