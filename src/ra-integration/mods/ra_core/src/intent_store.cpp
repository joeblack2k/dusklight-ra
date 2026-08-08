#include "intent_store.hpp"

#include "sha256.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstring>
#include <limits>
#include <new>
#include <utility>

namespace dusk::ra::core {
namespace {

constexpr std::array<std::uint8_t, 8> kMagic{{'D', 'U', 'S', 'K', 'I', 'N', 'T', '\0'}};
constexpr std::uint16_t kVersion = 1;
constexpr std::uint16_t kHeaderSize = 132;
constexpr std::size_t kIntentFixedSize = 62;

template <typename T>
bool all_zero(const T& value) noexcept {
  for (const auto byte : value) {
    if (byte != 0) {
      return false;
    }
  }
  return true;
}

bool add_size(std::size_t& total, std::size_t amount) noexcept {
  if (total > PERSISTENT_STORAGE_FILE_MAX_SIZE ||
      amount > PERSISTENT_STORAGE_FILE_MAX_SIZE - total) {
    return false;
  }
  total += amount;
  return true;
}

void wipe_bytes(void* data, std::size_t size) noexcept {
  volatile std::uint8_t* bytes = static_cast<volatile std::uint8_t*>(data);
  while (size-- != 0) {
    *bytes++ = 0;
  }
}

void wipe_intents(std::vector<DurableIntent>& intents) noexcept {
  for (DurableIntent& intent : intents) {
    wipe_bytes(intent.mapping_revision.data(), intent.mapping_revision.size());
    wipe_bytes(intent.evidence.data(), intent.evidence.size());
  }
  intents.clear();
}

bool valid_utf8(const std::vector<std::uint8_t>& value) noexcept {
  for (std::size_t index = 0; index < value.size();) {
    const std::uint8_t first = value[index++];
    if (first == 0) {
      return false;
    }
    if (first <= 0x7f) {
      continue;
    }

    std::size_t continuation_count = 0;
    std::uint32_t code_point = 0;
    if (first >= 0xc2 && first <= 0xdf) {
      continuation_count = 1;
      code_point = first & 0x1f;
    } else if (first >= 0xe0 && first <= 0xef) {
      continuation_count = 2;
      code_point = first & 0x0f;
    } else if (first >= 0xf0 && first <= 0xf4) {
      continuation_count = 3;
      code_point = first & 0x07;
    } else {
      return false;
    }
    if (continuation_count > value.size() - index) {
      return false;
    }
    for (std::size_t offset = 0; offset < continuation_count; ++offset) {
      const std::uint8_t next = value[index++];
      if ((next & 0xc0) != 0x80) {
        return false;
      }
      code_point = (code_point << 6) | (next & 0x3f);
    }
    if ((continuation_count == 2 && code_point < 0x800) ||
        (continuation_count == 3 && code_point < 0x10000) ||
        (code_point >= 0xd800 && code_point <= 0xdfff) || code_point > 0x10ffff) {
      return false;
    }
  }
  return true;
}

bool valid_revision(const std::string& value) noexcept {
  if (value.empty() || value.size() > IntentStore::kMaxMappingRevision) {
    return false;
  }
  for (const unsigned char character : value) {
    const bool lowercase = character >= 'a' && character <= 'z';
    const bool digit = character >= '0' && character <= '9';
    if (!lowercase && !digit && character != '-' && character != '_' &&
        character != '.' && character != '+' && character != ':') {
      return false;
    }
  }
  return true;
}

bool valid_game_hash(const std::array<char, 32>& value) noexcept {
  for (const unsigned char character : value) {
    const bool digit = character >= '0' && character <= '9';
    const bool lowercase = character >= 'a' && character <= 'f';
    if (!digit && !lowercase) {
      return false;
    }
  }
  return true;
}

class Writer {
 public:
  explicit Writer(std::vector<std::uint8_t>& bytes) noexcept : bytes_(bytes) {}

  void raw(const void* data, std::size_t size) noexcept {
    std::memcpy(bytes_.data() + offset_, data, size);
    offset_ += size;
  }
  void u8(std::uint8_t value) noexcept { bytes_[offset_++] = value; }
  void u16(std::uint16_t value) noexcept {
    u8(static_cast<std::uint8_t>(value));
    u8(static_cast<std::uint8_t>(value >> 8));
  }
  void u32(std::uint32_t value) noexcept {
    u16(static_cast<std::uint16_t>(value));
    u16(static_cast<std::uint16_t>(value >> 16));
  }
  void u64(std::uint64_t value) noexcept {
    u32(static_cast<std::uint32_t>(value));
    u32(static_cast<std::uint32_t>(value >> 32));
  }

 private:
  std::vector<std::uint8_t>& bytes_;
  std::size_t offset_ = 0;
};

class Reader {
 public:
  Reader(const std::uint8_t* data, std::size_t size) noexcept : data_(data), size_(size) {}

  bool raw(void* destination, std::size_t size) noexcept {
    if (size > size_ - offset_) {
      return false;
    }
    std::memcpy(destination, data_ + offset_, size);
    offset_ += size;
    return true;
  }
  bool u8(std::uint8_t& value) noexcept { return raw(&value, sizeof(value)); }
  bool u16(std::uint16_t& value) noexcept {
    std::uint8_t bytes[2];
    if (!raw(bytes, sizeof(bytes))) {
      return false;
    }
    value = bytes[0] | static_cast<std::uint16_t>(bytes[1]) << 8;
    return true;
  }
  bool u32(std::uint32_t& value) noexcept {
    std::uint16_t low;
    std::uint16_t high;
    if (!u16(low) || !u16(high)) {
      return false;
    }
    value = low | static_cast<std::uint32_t>(high) << 16;
    return true;
  }
  bool u64(std::uint64_t& value) noexcept {
    std::uint32_t low;
    std::uint32_t high;
    if (!u32(low) || !u32(high)) {
      return false;
    }
    value = low | static_cast<std::uint64_t>(high) << 32;
    return true;
  }
  std::size_t offset() const noexcept { return offset_; }

 private:
  const std::uint8_t* data_;
  std::size_t size_;
  std::size_t offset_ = 0;
};

IntentStoreResult map_storage_result(PersistentStorageResult result) noexcept {
  switch (result) {
    case PERSISTENT_STORAGE_OK:
      return IntentStoreResult::Ok;
    case PERSISTENT_STORAGE_NOT_FOUND:
      return IntentStoreResult::NotFound;
    case PERSISTENT_STORAGE_INVALID_ARGUMENT:
      return IntentStoreResult::InvalidArgument;
    case PERSISTENT_STORAGE_TOO_LARGE:
      return IntentStoreResult::TooLarge;
    case PERSISTENT_STORAGE_QUOTA_EXCEEDED:
      return IntentStoreResult::QuotaExceeded;
    case PERSISTENT_STORAGE_CORRUPT:
      return IntentStoreResult::Corrupt;
    case PERSISTENT_STORAGE_IO_ERROR:
    default:
      return IntentStoreResult::IoError;
  }
}

struct ReadBufferGuard {
  const PersistentStorageService* service;
  ModContext* context;
  ResourceBuffer* buffer;

  ~ReadBufferGuard() {
    if (buffer->data != nullptr) {
      service->free(context, buffer);
    }
  }
};

bool valid_intent(const DurableIntent& intent) noexcept {
  return intent.achievement_id != 0 && !all_zero(intent.fact_fingerprint) &&
         intent.fact_time_unix_ms != 0 && intent.sequence != 0 &&
         valid_revision(intent.mapping_revision) && !intent.evidence.empty() &&
         intent.evidence.size() <= IntentStore::kMaxEvidence && valid_utf8(intent.evidence);
}

bool valid_state(DurableIntentState state) noexcept {
  return state == DurableIntentState::Queued || state == DurableIntentState::Confirmed ||
         state == DurableIntentState::BlockedDefinitionChanged;
}

}  // namespace

std::string IntentStore::path_for(const IntentStoreIdentity& identity) {
  static constexpr char kHex[] = "0123456789abcdef";
  std::array<char, 10> game_id{};
  const auto game_id_result =
      std::to_chars(game_id.data(), game_id.data() + game_id.size(), identity.game_id);
  std::string path = "intents/";
  path.reserve(7 + identity.account_digest.size() * 2 + 1 +
               static_cast<std::size_t>(game_id_result.ptr - game_id.data()) + 1 +
               identity.game_hash.size() + 3);
  for (const std::uint8_t byte : identity.account_digest) {
    path.push_back(kHex[byte >> 4]);
    path.push_back(kHex[byte & 0x0f]);
  }
  path.push_back('/');
  path.append(game_id.data(), game_id_result.ptr);
  path.push_back('-');
  path.append(identity.game_hash.data(), identity.game_hash.size());
  path += ".v1";
  return path;
}

IntentStore::IntentStore(ModContext* context, const PersistentStorageService* storage,
                         const IntentStoreIdentity& identity) noexcept
    : creator_thread_(std::this_thread::get_id()),
      context_(context),
      storage_(storage),
      identity_(identity) {}

IntentStore::~IntentStore() {
  clear_current();
  accepting_ = false;
}

bool IntentStore::on_creator_thread() const noexcept {
  return std::this_thread::get_id() == creator_thread_;
}

bool IntentStore::valid_identity() const noexcept {
  return !all_zero(identity_.account_digest) && identity_.game_id != 0 &&
         valid_game_hash(identity_.game_hash);
}

bool IntentStore::valid_storage() const noexcept {
  return context_ != nullptr && storage_ != nullptr &&
         storage_->header.struct_size >= sizeof(PersistentStorageService) &&
         storage_->header.major_version == PERSISTENT_STORAGE_SERVICE_MAJOR &&
         storage_->header.minor_version >= PERSISTENT_STORAGE_SERVICE_MINOR &&
         storage_->read != nullptr && storage_->free != nullptr &&
         storage_->write != nullptr;
}

IntentStoreResult IntentStore::load() noexcept {
  if (!on_creator_thread() || !accepting_ || !valid_identity() || !valid_storage()) {
    return IntentStoreResult::Unavailable;
  }
  try {
    return load_impl();
  } catch (const std::bad_alloc&) {
    return IntentStoreResult::Unavailable;
  } catch (...) {
    return IntentStoreResult::Corrupt;
  }
}

IntentStoreResult IntentStore::load_impl() {
  ResourceBuffer buffer = RESOURCE_BUFFER_INIT;
  const std::string path = path_for(identity_);
  const PersistentStorageResult storage_result = storage_->read(context_, path.c_str(), &buffer);
  if (storage_result == PERSISTENT_STORAGE_NOT_FOUND) {
    clear_current();
    loaded_ = true;
    generation_ = 0;
    return IntentStoreResult::NotFound;
  }
  if (storage_result != PERSISTENT_STORAGE_OK) {
    return map_storage_result(storage_result);
  }
  ReadBufferGuard guard{storage_, context_, &buffer};
  if ((buffer.data == nullptr && buffer.size != 0) ||
      (buffer.data != nullptr && buffer.size < kHeaderSize) ||
      buffer.data == nullptr) {
    return IntentStoreResult::Corrupt;
  }

  Reader reader(static_cast<const std::uint8_t*>(buffer.data), buffer.size);
  std::array<std::uint8_t, 8> magic{};
  std::uint16_t version = 0;
  std::uint16_t header_size = 0;
  std::uint32_t total_size = 0;
  std::array<std::uint8_t, 32> account_digest{};
  std::uint32_t game_id = 0;
  std::array<char, 32> game_hash{};
  std::uint64_t generation = 0;
  std::uint32_t count = 0;
  std::uint32_t header_reserved = 0;
  std::array<std::uint8_t, 32> checksum{};
  bool valid = reader.raw(magic.data(), magic.size()) &&
               reader.u16(version) && reader.u16(header_size) && reader.u32(total_size) &&
               reader.raw(account_digest.data(), account_digest.size()) && reader.u32(game_id) &&
               reader.raw(game_hash.data(), game_hash.size()) && reader.u64(generation) &&
               reader.u32(count) && reader.u32(header_reserved) &&
               reader.raw(checksum.data(), checksum.size());
  valid = valid && magic == kMagic && version == kVersion &&
          header_size == kHeaderSize && total_size == buffer.size &&
          account_digest == identity_.account_digest && game_id == identity_.game_id &&
          game_hash == identity_.game_hash && count <= kMaxIntents &&
          header_reserved == 0 && generation == count;

  std::vector<DurableIntent> parsed;
  if (valid) {
    parsed.reserve(count);
    for (std::uint32_t index = 0; index < count && valid; ++index) {
      DurableIntent intent;
      std::uint16_t revision_size = 0;
      std::uint32_t evidence_size = 0;
      std::uint8_t state = 0;
      std::array<std::uint8_t, 3> reserved{};
      valid = reader.u32(intent.achievement_id) &&
              reader.raw(intent.fact_fingerprint.data(), intent.fact_fingerprint.size()) &&
              reader.u64(intent.fact_time_unix_ms) && reader.u64(intent.sequence) &&
              reader.u16(revision_size) && reader.u32(evidence_size) && reader.u8(state) &&
              reader.raw(reserved.data(), reserved.size());
      if (!valid || !valid_state(static_cast<DurableIntentState>(state)) ||
          reserved != std::array<std::uint8_t, 3>{} ||
          intent.achievement_id == 0 || all_zero(intent.fact_fingerprint) ||
          intent.fact_time_unix_ms == 0 || intent.sequence == 0 ||
          revision_size == 0 || revision_size > kMaxMappingRevision ||
          evidence_size == 0 || evidence_size > kMaxEvidence) {
        valid = false;
        break;
      }
      intent.mapping_revision.resize(revision_size);
      intent.evidence.resize(evidence_size);
      valid = reader.raw(intent.mapping_revision.data(), revision_size) &&
              reader.raw(intent.evidence.data(), evidence_size) &&
              valid_intent(intent);
      intent.state = static_cast<DurableIntentState>(state);
      for (const DurableIntent& existing : parsed) {
        if (existing.achievement_id == intent.achievement_id ||
            existing.fact_fingerprint == intent.fact_fingerprint) {
          valid = false;
        }
      }
      if (valid) {
        parsed.push_back(std::move(intent));
      }
    }
  }
  valid = valid && reader.offset() == buffer.size &&
          sha256(static_cast<const std::uint8_t*>(buffer.data) + kHeaderSize,
                 buffer.size - kHeaderSize) == checksum;
  if (!valid) {
    return IntentStoreResult::Corrupt;
  }

  clear_current();
  current_ = std::move(parsed);
  generation_ = generation;
  loaded_ = true;
  return IntentStoreResult::Ok;
}

IntentStoreResult IntentStore::append_durable(const DurableIntent& intent) noexcept {
  if (!on_creator_thread() || !accepting_ || !loaded_) {
    return IntentStoreResult::Unavailable;
  }
  try {
    return append_impl(intent);
  } catch (const std::bad_alloc&) {
    return IntentStoreResult::Unavailable;
  } catch (...) {
    return IntentStoreResult::InvalidArgument;
  }
}

IntentStoreResult IntentStore::append_impl(const DurableIntent& intent) {
  if (!valid_intent(intent)) {
    if (intent.mapping_revision.size() > kMaxMappingRevision) {
      return IntentStoreResult::TooLarge;
    }
    if (intent.evidence.size() > kMaxEvidence) {
      return IntentStoreResult::TooLarge;
    }
    return IntentStoreResult::InvalidArgument;
  }
  if (intent.state != DurableIntentState::Queued) {
    return IntentStoreResult::InvalidArgument;
  }
  if (current_.size() >= kMaxIntents) {
    return IntentStoreResult::TooLarge;
  }
  if (generation_ == std::numeric_limits<std::uint64_t>::max()) {
    return IntentStoreResult::TooLarge;
  }
  for (const DurableIntent& existing : current_) {
    if (existing.achievement_id == intent.achievement_id) {
      return IntentStoreResult::DuplicateAchievement;
    }
    if (existing.fact_fingerprint == intent.fact_fingerprint) {
      return IntentStoreResult::DuplicateFingerprint;
    }
  }

  std::vector<DurableIntent> candidate = current_;
  candidate.push_back(intent);
  return write_snapshot(candidate, generation_ + 1);
}

IntentStoreResult IntentStore::write_snapshot(std::vector<DurableIntent>& candidate,
                                              std::uint64_t generation) {
  std::size_t total_size = kHeaderSize;
  for (const DurableIntent& value : candidate) {
    if (!add_size(total_size, kIntentFixedSize) ||
        !add_size(total_size, value.mapping_revision.size()) ||
        !add_size(total_size, value.evidence.size())) {
      return IntentStoreResult::TooLarge;
    }
  }
  std::vector<std::uint8_t> encoded(total_size);
  struct EncodedWipeGuard {
    std::vector<std::uint8_t>* bytes;
    ~EncodedWipeGuard() {
      if (bytes != nullptr && !bytes->empty()) {
        wipe_bytes(bytes->data(), bytes->size());
      }
    }
  } encoded_guard{&encoded};
  Writer writer(encoded);
  writer.raw(kMagic.data(), kMagic.size());
  writer.u16(kVersion);
  writer.u16(kHeaderSize);
  writer.u32(static_cast<std::uint32_t>(total_size));
  writer.raw(identity_.account_digest.data(), identity_.account_digest.size());
  writer.u32(identity_.game_id);
  writer.raw(identity_.game_hash.data(), identity_.game_hash.size());
  writer.u64(generation);
  writer.u32(static_cast<std::uint32_t>(candidate.size()));
  writer.u32(0);
  std::array<std::uint8_t, 32> empty_checksum{};
  writer.raw(empty_checksum.data(), empty_checksum.size());
  for (const DurableIntent& value : candidate) {
    writer.u32(value.achievement_id);
    writer.raw(value.fact_fingerprint.data(), value.fact_fingerprint.size());
    writer.u64(value.fact_time_unix_ms);
    writer.u64(value.sequence);
    writer.u16(static_cast<std::uint16_t>(value.mapping_revision.size()));
    writer.u32(static_cast<std::uint32_t>(value.evidence.size()));
    writer.u8(static_cast<std::uint8_t>(value.state));
    writer.raw(empty_checksum.data(), 3);
    writer.raw(value.mapping_revision.data(), value.mapping_revision.size());
    writer.raw(value.evidence.data(), value.evidence.size());
  }
  const auto checksum = sha256(encoded.data() + kHeaderSize, encoded.size() - kHeaderSize);
  std::memcpy(encoded.data() + 100, checksum.data(), checksum.size());

  const std::string path = path_for(identity_);
  const PersistentStorageResult storage_result =
      storage_->write(context_, path.c_str(), encoded.data(), encoded.size());
  if (storage_result != PERSISTENT_STORAGE_OK) {
    return map_storage_result(storage_result);
  }

  current_.swap(candidate);
  wipe_intents(candidate);
  generation_ = generation;
  return IntentStoreResult::Ok;
}

IntentStoreResult IntentStore::reconcile(
    const std::vector<std::uint32_t>& remote_unlocks,
    const std::vector<IntentMappingRevision>& mappings) noexcept {
  if (!on_creator_thread() || !accepting_ || !loaded_) {
    return IntentStoreResult::Unavailable;
  }
  try {
    if (remote_unlocks.size() > kMaxReconciliationInputs ||
        mappings.size() > kMaxReconciliationInputs) {
      return IntentStoreResult::TooLarge;
    }
    for (std::size_t i = 0; i < remote_unlocks.size(); ++i) {
      if (remote_unlocks[i] == 0) return IntentStoreResult::InvalidArgument;
      for (std::size_t j = 0; j < i; ++j)
        if (remote_unlocks[i] == remote_unlocks[j]) return IntentStoreResult::InvalidArgument;
    }
    for (std::size_t i = 0; i < mappings.size(); ++i) {
      if (mappings[i].achievement_id == 0 || !valid_revision(mappings[i].revision))
        return IntentStoreResult::InvalidArgument;
      for (std::size_t j = 0; j < i; ++j)
        if (mappings[i].achievement_id == mappings[j].achievement_id)
          return IntentStoreResult::InvalidArgument;
    }
    std::vector<DurableIntent> candidate = current_;
    bool changed = false;
    for (DurableIntent& value : candidate) {
      if (value.state == DurableIntentState::Confirmed) continue;
      // ponytail: bounded O(n*m) scan is sufficient under the 4096-input contract;
      // use indexed sets only if reconciliation becomes a measured hotspot.
      const bool unlocked = std::find(remote_unlocks.begin(), remote_unlocks.end(),
                                      value.achievement_id) != remote_unlocks.end();
      DurableIntentState next = DurableIntentState::BlockedDefinitionChanged;
      if (unlocked) {
        next = DurableIntentState::Confirmed;
      } else {
        for (const IntentMappingRevision& mapping : mappings) {
          if (mapping.achievement_id == value.achievement_id &&
              mapping.revision == value.mapping_revision) {
            next = DurableIntentState::Queued;
            break;
          }
        }
      }
      if (next != value.state) {
        value.state = next;
        changed = true;
      }
    }
    if (!changed) return IntentStoreResult::Ok;
    return write_snapshot(candidate, generation_);
  } catch (const std::bad_alloc&) {
    return IntentStoreResult::Unavailable;
  } catch (...) {
    return IntentStoreResult::InvalidArgument;
  }
}

IntentStoreResult IntentStore::confirm_durable(std::uint32_t achievement_id,
                                               std::uint64_t sequence) noexcept {
  if (achievement_id == 0 || sequence == 0) {
    return IntentStoreResult::InvalidArgument;
  }
  if (!on_creator_thread() || !accepting_ || !loaded_) {
    return IntentStoreResult::Unavailable;
  }
  try {
    std::vector<DurableIntent> candidate = current_;
    for (DurableIntent& value : candidate) {
      if (value.achievement_id != achievement_id) continue;
      if (value.sequence != sequence || value.state != DurableIntentState::Queued) {
        return IntentStoreResult::InvalidArgument;
      }
      value.state = DurableIntentState::Confirmed;
      return write_snapshot(candidate, generation_);
    }
    return IntentStoreResult::NotFound;
  } catch (const std::bad_alloc&) {
    return IntentStoreResult::Unavailable;
  } catch (...) {
    return IntentStoreResult::InvalidArgument;
  }
}

IntentStoreResult IntentStore::view(IntentStoreView* output) const noexcept {
  if (output == nullptr) {
    return IntentStoreResult::InvalidArgument;
  }
  if (!on_creator_thread() || !accepting_ || !loaded_) {
    return IntentStoreResult::Unavailable;
  }
  output->intents = &current_;
  output->generation = generation_;
  return IntentStoreResult::Ok;
}

IntentStoreResult IntentStore::contains_achievement(std::uint32_t achievement_id,
                                                    bool* output) const noexcept {
  if (output == nullptr) {
    return IntentStoreResult::InvalidArgument;
  }
  IntentStoreView view_result;
  const IntentStoreResult result = view(&view_result);
  if (result != IntentStoreResult::Ok) {
    return result;
  }
  *output = std::any_of(current_.begin(), current_.end(),
                        [achievement_id](const DurableIntent& value) {
                          return value.achievement_id == achievement_id;
                        });
  return IntentStoreResult::Ok;
}

IntentStoreResult IntentStore::contains_fingerprint(
    const std::array<std::uint8_t, 32>& fingerprint, bool* output) const noexcept {
  if (output == nullptr) {
    return IntentStoreResult::InvalidArgument;
  }
  IntentStoreView view_result;
  const IntentStoreResult result = view(&view_result);
  if (result != IntentStoreResult::Ok) {
    return result;
  }
  *output = std::any_of(current_.begin(), current_.end(),
                        [&fingerprint](const DurableIntent& value) {
                          return value.fact_fingerprint == fingerprint;
                        });
  return IntentStoreResult::Ok;
}

void IntentStore::clear_current() noexcept {
  for (DurableIntent& intent : current_) {
    std::fill(intent.mapping_revision.begin(), intent.mapping_revision.end(), '\0');
    std::fill(intent.evidence.begin(), intent.evidence.end(), 0);
  }
  current_.clear();
  generation_ = 0;
  loaded_ = false;
}

IntentStoreResult IntentStore::shutdown() noexcept {
  if (!on_creator_thread()) {
    return IntentStoreResult::Unavailable;
  }
  clear_current();
  accepting_ = false;
  return IntentStoreResult::Ok;
}

}  // namespace dusk::ra::core
