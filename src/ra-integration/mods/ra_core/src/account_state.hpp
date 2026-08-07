#pragma once

#include "mods/svc/secret_storage.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <thread>

namespace dusk::ra::core {

enum class AccountStateResult {
  Ok,
  NotFound,
  InvalidArgument,
  TooLarge,
  Unavailable,
  Corrupt,
  KeyInvalidated,
  IoError,
};

struct AccountView {
  const std::uint8_t* username = nullptr;
  std::size_t username_size = 0;
  const std::uint8_t* display_name = nullptr;
  std::size_t display_name_size = 0;
  const std::uint8_t* token = nullptr;
  std::size_t token_size = 0;
};

struct AccountRecord {
  static constexpr std::size_t kUsernameMax = 256;
  static constexpr std::size_t kDisplayNameMax = 256;
  static constexpr std::size_t kTokenMax = 512;

  std::array<std::uint8_t, kUsernameMax> username{};
  std::array<std::uint8_t, kDisplayNameMax> display_name{};
  std::array<std::uint8_t, kTokenMax> token{};
  std::uint16_t username_size = 0;
  std::uint16_t display_name_size = 0;
  std::uint16_t token_size = 0;

  AccountRecord() = default;
  ~AccountRecord();
  AccountRecord(const AccountRecord&) = delete;
  AccountRecord& operator=(const AccountRecord&) = delete;
  AccountRecord(AccountRecord&& other) noexcept;
  AccountRecord& operator=(AccountRecord&& other) noexcept;

  void clear() noexcept;
};

class AccountState {
 public:
  static constexpr const char* kModId = "dev.dusklight.ra.core";
  static constexpr const char* kKey = "account.v1";

  AccountState(ModContext* context, const SecretStorageService* storage) noexcept;
  ~AccountState();

  AccountState(const AccountState&) = delete;
  AccountState& operator=(const AccountState&) = delete;

  AccountStateResult load() noexcept;
  AccountStateResult store(AccountRecord&& candidate) noexcept;
  AccountStateResult remove() noexcept;
  AccountStateResult view(AccountView* out) const noexcept;
  AccountStateResult shutdown() noexcept;

 private:
  bool on_creator_thread() const noexcept;
  bool valid_storage() const noexcept;
  void clear_current() noexcept;

  const std::thread::id creator_thread_;
  ModContext* const context_;
  const SecretStorageService* const storage_;
  AccountRecord current_;
  bool has_current_ = false;
  bool accepting_ = true;
};

}  // namespace dusk::ra::core
