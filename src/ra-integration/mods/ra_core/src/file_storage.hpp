#pragma once

#include "mods/svc/host.h"
#include "mods/svc/persistent_storage.h"
#include "mods/svc/secret_storage.h"

#include <filesystem>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace dusk::ra::core {

// First-version fallback for hosts that publish no durable storage service. Android keeps using
// the host secret service; other platforms use the host's private data directory without encryption.
class FileStorage final {
 public:
  FileStorage(const HostService* host, ModContext* context) noexcept;
  ~FileStorage();

  FileStorage(const FileStorage&) = delete;
  FileStorage& operator=(const FileStorage&) = delete;

  bool ready() const noexcept { return ready_; }
  const PersistentStorageService* persistent_service() const noexcept { return &persistent_; }
  const SecretStorageService* secret_service() const noexcept { return &secret_; }

 private:
  enum class Result { Ok, NotFound, InvalidArgument, TooLarge, Corrupt, IoError };

  struct BufferOwner {
    ModContext* context = nullptr;
    std::size_t size = 0;
  };

  static PersistentStorageResult persistent_read(
      ModContext*, const char*, ResourceBuffer*);
  static void persistent_free(ModContext*, ResourceBuffer*);
  static PersistentStorageResult persistent_write(
      ModContext*, const char*, const void*, std::size_t);
  static PersistentStorageResult persistent_remove(ModContext*, const char*);
  static SecretStorageResult secret_get(ModContext*, const char*, ResourceBuffer*);
  static void secret_free(ModContext*, ResourceBuffer*);
  static SecretStorageResult secret_put(ModContext*, const char*, const void*, std::size_t);
  static SecretStorageResult secret_remove(ModContext*, const char*);

  Result read(bool secret, ModContext*, const char*, ResourceBuffer*);
  void release(ModContext*, ResourceBuffer*);
  Result write(bool secret, ModContext*, const char*, const void*, std::size_t);
  Result remove(bool secret, ModContext*, const char*);
  bool valid_key(bool secret, const char*) const noexcept;
  std::filesystem::path path_for(bool secret, const char*) const;
  bool write_file(const std::filesystem::path&, const void*, std::size_t) const noexcept;
  void wipe(void*, std::size_t) const noexcept;

  static FileStorage* active_;
  ModContext* const context_;
  std::filesystem::path root_;
  bool ready_ = false;
  mutable std::mutex mutex_;
  std::unordered_map<void*, BufferOwner> buffers_;
  PersistentStorageService persistent_{};
  SecretStorageService secret_{};
};

}  // namespace dusk::ra::core
