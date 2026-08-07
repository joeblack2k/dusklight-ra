#include "account_state.hpp"

#include <cstring>

namespace dusk::ra::core {
namespace {

constexpr std::array<std::uint8_t, 8> kMagic{{'D', 'U', 'S', 'K', 'R', 'A', '1', '\0'}};
constexpr std::size_t kHeaderSize = 16;
constexpr std::size_t kRecordSize =
    kHeaderSize + AccountRecord::kUsernameMax + AccountRecord::kDisplayNameMax +
    AccountRecord::kTokenMax;

void wipe(void* data, std::size_t size) noexcept {
  volatile std::uint8_t* bytes = static_cast<volatile std::uint8_t*>(data);
  while (size--) *bytes++ = 0;
}

std::uint16_t read_u16(const std::uint8_t* input) noexcept {
  return static_cast<std::uint16_t>(input[0]) |
         static_cast<std::uint16_t>(static_cast<std::uint16_t>(input[1]) << 8);
}

void write_u16(std::uint8_t* output, std::uint16_t value) noexcept {
  output[0] = static_cast<std::uint8_t>(value);
  output[1] = static_cast<std::uint8_t>(value >> 8);
}

bool valid_utf8_no_nul(const std::uint8_t* value, std::size_t size) noexcept {
  for (std::size_t index = 0; index < size;) {
    const std::uint8_t first = value[index];
    if (first == 0) return false;
    if (first <= 0x7f) {
      ++index;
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
    if (continuation_count > size - index - 1) return false;
    for (std::size_t offset = 1; offset <= continuation_count; ++offset) {
      const std::uint8_t next = value[index + offset];
      if ((next & 0xc0) != 0x80) return false;
      code_point = (code_point << 6) | (next & 0x3f);
    }
    if ((continuation_count == 2 && code_point < 0x800) ||
        (continuation_count == 3 && code_point < 0x10000) ||
        (code_point >= 0xd800 && code_point <= 0xdfff) || code_point > 0x10ffff)
      return false;
    index += continuation_count + 1;
  }
  return true;
}

bool valid_token_no_nul(const std::uint8_t* value, std::size_t size) noexcept {
  for (std::size_t index = 0; index < size; ++index)
    if (value[index] == 0) return false;
  return true;
}

bool valid_record(const AccountRecord& record) noexcept {
  return record.username_size >= 1 && record.username_size <= AccountRecord::kUsernameMax &&
         record.display_name_size >= 1 &&
         record.display_name_size <= AccountRecord::kDisplayNameMax && record.token_size >= 1 &&
         record.token_size <= AccountRecord::kTokenMax &&
         valid_utf8_no_nul(record.username.data(), record.username_size) &&
         valid_utf8_no_nul(record.display_name.data(), record.display_name_size) &&
         valid_token_no_nul(record.token.data(), record.token_size);
}

bool decode_record(const std::uint8_t* bytes, std::size_t size, AccountRecord& out) noexcept {
  if (bytes == nullptr || size < kHeaderSize || size > kRecordSize ||
      std::memcmp(bytes, kMagic.data(), kMagic.size()) != 0 || read_u16(bytes + 8) != 1)
    return false;

  const std::uint16_t username_size = read_u16(bytes + 10);
  const std::uint16_t display_name_size = read_u16(bytes + 12);
  const std::uint16_t token_size = read_u16(bytes + 14);
  if (username_size < 1 || username_size > AccountRecord::kUsernameMax || display_name_size < 1 ||
      display_name_size > AccountRecord::kDisplayNameMax || token_size < 1 ||
      token_size > AccountRecord::kTokenMax)
    return false;

  const std::size_t total = kHeaderSize + static_cast<std::size_t>(username_size) +
                            static_cast<std::size_t>(display_name_size) +
                            static_cast<std::size_t>(token_size);
  if (total != size) return false;

  std::size_t offset = kHeaderSize;
  std::memcpy(out.username.data(), bytes + offset, username_size);
  offset += username_size;
  std::memcpy(out.display_name.data(), bytes + offset, display_name_size);
  offset += display_name_size;
  std::memcpy(out.token.data(), bytes + offset, token_size);
  out.username_size = username_size;
  out.display_name_size = display_name_size;
  out.token_size = token_size;
  return valid_record(out);
}

void encode_record(const AccountRecord& record, std::array<std::uint8_t, kRecordSize>& out,
                   std::size_t& out_size) noexcept {
  wipe(out.data(), out.size());
  std::memcpy(out.data(), kMagic.data(), kMagic.size());
  write_u16(out.data() + 8, 1);
  write_u16(out.data() + 10, record.username_size);
  write_u16(out.data() + 12, record.display_name_size);
  write_u16(out.data() + 14, record.token_size);
  std::size_t offset = kHeaderSize;
  std::memcpy(out.data() + offset, record.username.data(), record.username_size);
  offset += record.username_size;
  std::memcpy(out.data() + offset, record.display_name.data(), record.display_name_size);
  offset += record.display_name_size;
  std::memcpy(out.data() + offset, record.token.data(), record.token_size);
  out_size = offset + record.token_size;
}

AccountStateResult map_result(SecretStorageResult result) noexcept {
  switch (result) {
    case SECRET_STORAGE_OK:
      return AccountStateResult::Ok;
    case SECRET_STORAGE_NOT_FOUND:
      return AccountStateResult::NotFound;
    case SECRET_STORAGE_INVALID_ARGUMENT:
      return AccountStateResult::InvalidArgument;
    case SECRET_STORAGE_TOO_LARGE:
      return AccountStateResult::TooLarge;
    case SECRET_STORAGE_UNAVAILABLE:
      return AccountStateResult::Unavailable;
    case SECRET_STORAGE_CORRUPT:
      return AccountStateResult::Corrupt;
    case SECRET_STORAGE_KEY_INVALIDATED:
      return AccountStateResult::KeyInvalidated;
    case SECRET_STORAGE_IO_ERROR:
      return AccountStateResult::IoError;
  }
  return AccountStateResult::Unavailable;
}

}  // namespace

AccountRecord::~AccountRecord() { clear(); }

AccountRecord::AccountRecord(AccountRecord&& other) noexcept {
  std::memcpy(username.data(), other.username.data(), username.size());
  std::memcpy(display_name.data(), other.display_name.data(), display_name.size());
  std::memcpy(token.data(), other.token.data(), token.size());
  username_size = other.username_size;
  display_name_size = other.display_name_size;
  token_size = other.token_size;
  other.clear();
}

AccountRecord& AccountRecord::operator=(AccountRecord&& other) noexcept {
  if (this == &other) return *this;
  clear();
  std::memcpy(username.data(), other.username.data(), username.size());
  std::memcpy(display_name.data(), other.display_name.data(), display_name.size());
  std::memcpy(token.data(), other.token.data(), token.size());
  username_size = other.username_size;
  display_name_size = other.display_name_size;
  token_size = other.token_size;
  other.clear();
  return *this;
}

void AccountRecord::clear() noexcept {
  wipe(username.data(), username.size());
  wipe(display_name.data(), display_name.size());
  wipe(token.data(), token.size());
  username_size = 0;
  display_name_size = 0;
  token_size = 0;
}

AccountState::AccountState(ModContext* context, const SecretStorageService* storage) noexcept
    : creator_thread_(std::this_thread::get_id()), context_(context), storage_(storage) {}

AccountState::~AccountState() { clear_current(); }

AccountStateResult AccountState::load() noexcept {
  if (!on_creator_thread()) return AccountStateResult::Unavailable;
  clear_current();
  if (!accepting_ || !valid_storage()) return AccountStateResult::Unavailable;

  ResourceBuffer buffer = RESOURCE_BUFFER_INIT;
  const SecretStorageResult result = storage_->get(context_, kKey, &buffer);
  if (result != SECRET_STORAGE_OK) return map_result(result);

  AccountRecord decoded;
  const bool valid = decode_record(static_cast<const std::uint8_t*>(buffer.data), buffer.size, decoded);
  storage_->free(context_, &buffer);
  if (!valid) return AccountStateResult::Corrupt;

  current_ = std::move(decoded);
  has_current_ = true;
  return AccountStateResult::Ok;
}

AccountStateResult AccountState::store(AccountRecord&& candidate) noexcept {
  if (!on_creator_thread()) return AccountStateResult::Unavailable;
  if (!accepting_ || !valid_storage()) return AccountStateResult::Unavailable;
  if (!valid_record(candidate)) return AccountStateResult::InvalidArgument;

  std::array<std::uint8_t, kRecordSize> encoded{};
  std::size_t encoded_size = 0;
  encode_record(candidate, encoded, encoded_size);
  const SecretStorageResult result = storage_->put(context_, kKey, encoded.data(), encoded_size);
  wipe(encoded.data(), encoded.size());
  if (result != SECRET_STORAGE_OK) return map_result(result);

  current_ = std::move(candidate);
  has_current_ = true;
  return AccountStateResult::Ok;
}

AccountStateResult AccountState::remove() noexcept {
  if (!on_creator_thread()) return AccountStateResult::Unavailable;
  if (!accepting_ || !valid_storage()) return AccountStateResult::Unavailable;

  const SecretStorageResult result = storage_->remove(context_, kKey);
  if (result == SECRET_STORAGE_OK || result == SECRET_STORAGE_NOT_FOUND) clear_current();
  return map_result(result);
}

AccountStateResult AccountState::view(AccountView* out) const noexcept {
  if (!on_creator_thread() || !accepting_ || !valid_storage()) return AccountStateResult::Unavailable;
  if (out == nullptr) return AccountStateResult::InvalidArgument;
  *out = AccountView{};
  if (!has_current_) return AccountStateResult::NotFound;
  out->username = current_.username.data();
  out->username_size = current_.username_size;
  out->display_name = current_.display_name.data();
  out->display_name_size = current_.display_name_size;
  out->token = current_.token.data();
  out->token_size = current_.token_size;
  return AccountStateResult::Ok;
}

AccountStateResult AccountState::shutdown() noexcept {
  if (!on_creator_thread()) return AccountStateResult::Unavailable;
  clear_current();
  accepting_ = false;
  return AccountStateResult::Ok;
}

bool AccountState::on_creator_thread() const noexcept {
  return std::this_thread::get_id() == creator_thread_;
}

bool AccountState::valid_storage() const noexcept {
  return context_ != nullptr && storage_ != nullptr &&
         storage_->header.struct_size >= sizeof(SecretStorageService) &&
         storage_->header.major_version == SECRET_STORAGE_SERVICE_MAJOR &&
         storage_->header.minor_version >= SECRET_STORAGE_SERVICE_MINOR &&
         storage_->get != nullptr && storage_->free != nullptr && storage_->put != nullptr &&
         storage_->remove != nullptr;
}

void AccountState::clear_current() noexcept {
  current_.clear();
  has_current_ = false;
}

}  // namespace dusk::ra::core
