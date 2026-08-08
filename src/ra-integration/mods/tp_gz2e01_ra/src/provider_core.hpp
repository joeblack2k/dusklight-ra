#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace dusk::ra::tp {

constexpr std::size_t kMaxEvidenceBytes = 8192;
constexpr std::size_t kMaxQueuedEvents = 64;

enum class EventKind { Edge, AttemptBegin, AttemptComplete, AttemptFail };
struct Snapshot {
  std::uint64_t generation = 0;
  std::string state;
  std::string attempt_id;
  std::string evidence;
  bool save_loaded = false;
};
struct Event {
  std::uint64_t sequence = 0;
  std::uint64_t generation = 0;
  EventKind kind = EventKind::Edge;
  std::string value;
};
struct EdgeRule {
  std::string fact_id;
  std::string edge;
};
struct StateRule {
  std::string fact_id;
  std::string state;
  bool enabled = false;
  bool allow_on_load = false;
};
struct AttemptRule {
  std::string fact_id;
  std::string attempt_id;
};
struct Fact {
  std::string fact_id;
  std::string evidence;
  std::array<std::uint8_t, 32> fingerprint{};
};

class ProviderCore {
 public:
  ProviderCore(std::string game_hash, std::string provider_version,
               EdgeRule edge = {}, StateRule state = {}, AttemptRule attempt = {});

  bool enqueue(Event event);
  bool update(const Snapshot& snapshot);
  bool reset_generation(std::uint64_t generation);
  std::vector<Fact> drain_facts();
  bool failed() const noexcept { return failed_; }

 private:
  bool valid_text(std::string_view value) const noexcept;
  void emit(std::string_view fact_id, std::string_view evidence, std::string_view attempt_id);
  void fail() noexcept { failed_ = true; queue_.clear(); }

  std::string game_hash_, provider_version_;
  EdgeRule edge_;
  StateRule state_;
  AttemptRule attempt_;
  std::deque<Event> queue_;
  std::vector<Fact> facts_;
  std::unordered_set<std::string> fingerprints_;
  std::uint64_t generation_ = 0;
  std::uint64_t next_sequence_ = 1;
  bool failed_ = false;
  bool attempt_active_ = false;
  bool attempt_abandoned_ = false;
  bool edge_seen_ = false;
};

}  // namespace dusk::ra::tp
