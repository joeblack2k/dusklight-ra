#include "intent_store.hpp"

#include <algorithm>

namespace dusk::ra::core {

IntentStoreResult IntentStore::confirm_durable(
    std::uint32_t achievement_id, std::uint64_t sequence) noexcept {
  if (achievement_id == 0 || sequence == 0)
    return IntentStoreResult::InvalidArgument;
  if (!on_creator_thread() || !accepting_ || !loaded_)
    return IntentStoreResult::Unavailable;
  try {
    const auto existing = std::find_if(
        current_.begin(), current_.end(),
        [achievement_id](const DurableIntent& value) {
          return value.achievement_id == achievement_id;
        });
    if (existing == current_.end()) return IntentStoreResult::NotFound;
    if (existing->sequence != sequence ||
        existing->state != DurableIntentState::Queued)
      return IntentStoreResult::InvalidArgument;
    const auto index = static_cast<std::size_t>(existing - current_.begin());
    std::vector<DurableIntent> candidate = current_;
    candidate[index].state = DurableIntentState::Confirmed;
    return write_snapshot(candidate, generation_);
  } catch (const std::bad_alloc&) {
    return IntentStoreResult::Unavailable;
  } catch (...) {
    return IntentStoreResult::InvalidArgument;
  }
}

}  // namespace dusk::ra::core
