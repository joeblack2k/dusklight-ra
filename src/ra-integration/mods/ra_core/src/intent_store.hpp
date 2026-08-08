#pragma once

#include "mods/svc/persistent_storage.h"

#include <array>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace dusk::ra::core {

enum class IntentStoreResult {
  Ok,
  NotFound,
  InvalidArgument,
  DuplicateAchievement,
  DuplicateFingerprint,
  TooLarge,
  QuotaExceeded,
  Corrupt,
  IoError,
  Unavailable,
};

enum class DurableIntentState : std::uint8_t {
  Queued = 0,
  Confirmed = 1,
  BlockedDefinitionChanged = 2,
};

struct IntentStoreIdentity {
  std::array<std::uint8_t, 32> account_digest{};
  std::uint32_t game_id = 0;
  std::array<char, 32> game_hash{};
};

struct DurableIntent {
  std::uint32_t achievement_id = 0;
  std::array<std::uint8_t, 32> fact_fingerprint{};
  std::uint64_t fact_time_unix_ms = 0;
  std::uint64_t sequence = 0;
  std::string mapping_revision;
  std::vector<std::uint8_t> evidence;
  DurableIntentState state = DurableIntentState::Queued;
};

struct IntentMappingRevision {
  std::uint32_t achievement_id = 0;
  std::string revision;
};

struct IntentStoreView {
  const std::vector<DurableIntent>* intents = nullptr;
  std::uint64_t generation = 0;
};

class IntentStore {
 public:
  static constexpr std::size_t kMaxIntents = 256;
  static constexpr std::size_t kMaxReconciliationInputs = 4096;
  static constexpr std::size_t kMaxMappingRevision = 128;
  static constexpr std::size_t kMaxEvidence = 8192;

  IntentStore(ModContext*, const PersistentStorageService*, const IntentStoreIdentity&) noexcept;
  ~IntentStore();
  IntentStore(const IntentStore&) = delete;
  IntentStore& operator=(const IntentStore&) = delete;

  IntentStoreResult load() noexcept;
  IntentStoreResult append_durable(const DurableIntent&) noexcept;
  IntentStoreResult reconcile(const std::vector<std::uint32_t>& remote_unlocks,
                              const std::vector<IntentMappingRevision>& mappings) noexcept;
  IntentStoreResult confirm_durable(std::uint32_t achievement_id,
                                    std::uint64_t sequence) noexcept;
  IntentStoreResult view(IntentStoreView*) const noexcept;
  IntentStoreResult contains_achievement(std::uint32_t, bool*) const noexcept;
  IntentStoreResult contains_fingerprint(const std::array<std::uint8_t, 32>&, bool*) const noexcept;
  IntentStoreResult shutdown() noexcept;
  static std::string path_for(const IntentStoreIdentity&);

 private:
  IntentStoreResult load_impl();
  IntentStoreResult append_impl(const DurableIntent&);
  IntentStoreResult write_snapshot(std::vector<DurableIntent>&, std::uint64_t);
  bool on_creator_thread() const noexcept;
  bool valid_storage() const noexcept;
  bool valid_identity() const noexcept;
  void clear_current() noexcept;
  const std::thread::id creator_thread_;
  ModContext* const context_;
  const PersistentStorageService* const storage_;
  const IntentStoreIdentity identity_;
  std::vector<DurableIntent> current_;
  std::uint64_t generation_ = 0;
  bool loaded_ = false;
  bool accepting_ = true;
};
}  // namespace dusk::ra::core
