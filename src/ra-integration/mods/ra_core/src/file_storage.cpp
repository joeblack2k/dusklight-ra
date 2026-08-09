#include "file_storage.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string_view>
#include <system_error>

namespace dusk::ra::core {
namespace {

constexpr std::size_t kMaxPath = PERSISTENT_STORAGE_PATH_MAX_SIZE;
constexpr std::size_t kMaxSegment = PERSISTENT_STORAGE_SEGMENT_MAX_SIZE;
constexpr std::size_t kMaxPersistentValue = PERSISTENT_STORAGE_FILE_MAX_SIZE;
constexpr std::size_t kMaxSecretValue = SECRET_STORAGE_VALUE_MAX_SIZE;

bool valid_segment(std::string_view segment) noexcept {
  if (segment.empty() || segment.size() > kMaxSegment || segment.front() == '.') return false;
  return std::all_of(segment.begin(), segment.end(), [](unsigned char value) {
    return (value >= 'a' && value <= 'z') || (value >= '0' && value <= '9') ||
           value == '_' || value == '.' || value == '-';
  });
}

bool bounded_text(const char* value, std::size_t maximum, std::string_view& out) noexcept {
  if (!value) return false;
  const void* end = std::memchr(value, '\0', maximum + 1);
  if (!end) return false;
  out = std::string_view(value, static_cast<const char*>(end) - value);
  return true;
}

}  // namespace

FileStorage* FileStorage::active_ = nullptr;

FileStorage::FileStorage(const HostService* host, ModContext* context) noexcept
    : context_(context) {
  persistent_ = {
      SERVICE_HEADER(PersistentStorageService, PERSISTENT_STORAGE_SERVICE_MAJOR,
                     PERSISTENT_STORAGE_SERVICE_MINOR),
      persistent_read, persistent_free, persistent_write, persistent_remove};
  secret_ = {SERVICE_HEADER(SecretStorageService, SECRET_STORAGE_SERVICE_MAJOR,
                            SECRET_STORAGE_SERVICE_MINOR),
             secret_get, secret_free, secret_put, secret_remove};
  if (!host || !context_) return;

  const char* base = nullptr;
#if defined(HOST_SERVICE_MINOR) && HOST_SERVICE_MINOR >= 2u
  if (host->header.struct_size >=
          offsetof(HostService, data_dir) + sizeof(HostService::data_dir) &&
      host->data_dir && host->data_dir(context_, &base) == MOD_OK && base && base[0]) {
    root_ = std::filesystem::path(base) / "ra_core_storage";
  }
#endif
  if (root_.empty() && host->mod_dir) {
    base = host->mod_dir(context_);
    if (base && base[0]) root_ = std::filesystem::path(base) / "ra_core_storage";
  }
  if (root_.empty()) return;

  std::error_code error;
  std::filesystem::create_directories(root_, error);
  if (error) return;
  active_ = this;
  ready_ = true;
}

FileStorage::~FileStorage() {
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& [data, owner] : buffers_) {
    wipe(data, owner.size);
    std::free(data);
  }
  buffers_.clear();
  if (active_ == this) active_ = nullptr;
}

bool FileStorage::valid_key(bool secret, const char* raw) const noexcept {
  std::string_view value;
  if (!bounded_text(raw, secret ? SECRET_STORAGE_KEY_MAX_SIZE : kMaxPath, value) ||
      value.empty() || value.front() == '.')
    return false;
  if (secret) {
    return std::all_of(value.begin(), value.end(), [](unsigned char character) {
      return (character >= 'a' && character <= 'z') ||
             (character >= '0' && character <= '9') || character == '_' ||
             character == '.' || character == '-';
    });
  }

  std::size_t start = 0;
  while (start < value.size()) {
    const std::size_t end = value.find('/', start);
    const std::string_view segment = value.substr(
        start, end == std::string_view::npos ? end : end - start);
    if (!valid_segment(segment)) return false;
    if (end == std::string_view::npos) return true;
    start = end + 1;
  }
  return false;
}

std::filesystem::path FileStorage::path_for(bool secret, const char* raw) const {
  std::filesystem::path path = root_ / (secret ? "secrets" : "persistent");
  std::string_view value;
  bounded_text(raw, secret ? SECRET_STORAGE_KEY_MAX_SIZE : kMaxPath, value);
  std::size_t start = 0;
  while (start < value.size()) {
    const std::size_t end = secret ? std::string_view::npos : value.find('/', start);
    path /= std::string(value.substr(start, end == std::string_view::npos ? end : end - start));
    if (end == std::string_view::npos) break;
    start = end + 1;
  }
  return path;
}

FileStorage::Result FileStorage::read(
    bool secret, ModContext* context, const char* key, ResourceBuffer* out) {
  if (!out || out->struct_size < sizeof(ResourceBuffer))
    return Result::InvalidArgument;
  out->data = nullptr;
  out->size = 0;
  if (!ready_ || context != context_ || !valid_key(secret, key))
    return Result::InvalidArgument;

  const auto path = path_for(secret, key);
  std::error_code error;
  const auto size = std::filesystem::file_size(path, error);
  if (error) {
    return error == std::errc::no_such_file_or_directory ? Result::NotFound : Result::IoError;
  }
  const std::size_t maximum = secret ? kMaxSecretValue : kMaxPersistentValue;
  if (size > maximum) return Result::Corrupt;
  if (size == 0) return Result::Ok;

  void* data = std::malloc(static_cast<std::size_t>(size));
  if (!data) return Result::IoError;
  std::ifstream input(path, std::ios::binary);
  input.read(static_cast<char*>(data), static_cast<std::streamsize>(size));
  if (!input || static_cast<std::size_t>(input.gcount()) != size) {
    wipe(data, static_cast<std::size_t>(size));
    std::free(data);
    return Result::IoError;
  }
  {
    std::lock_guard<std::mutex> lock(mutex_);
    try {
      buffers_.emplace(data, BufferOwner{context, static_cast<std::size_t>(size)});
    } catch (...) {
      wipe(data, static_cast<std::size_t>(size));
      std::free(data);
      return Result::IoError;
    }
  }
  out->data = data;
  out->size = static_cast<std::size_t>(size);
  return Result::Ok;
}

void FileStorage::release(ModContext* context, ResourceBuffer* buffer) {
  if (!buffer || buffer->struct_size < sizeof(ResourceBuffer) || !buffer->data) return;
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = buffers_.find(buffer->data);
  if (found == buffers_.end() || found->second.context != context) return;
  wipe(buffer->data, found->second.size);
  std::free(buffer->data);
  buffers_.erase(found);
  buffer->data = nullptr;
  buffer->size = 0;
}

bool FileStorage::write_file(
    const std::filesystem::path& path, const void* data, std::size_t size) const noexcept {
  std::error_code error;
  std::filesystem::create_directories(path.parent_path(), error);
  if (error) return false;
  const auto temporary = path.string() + ".tmp";
  std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
  if (!output) return false;
  if (size != 0) output.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
  output.flush();
  if (!output) {
    output.close();
    std::error_code cleanup_error;
    std::filesystem::remove(temporary, cleanup_error);
    return false;
  }
  output.close();
  std::filesystem::remove(path, error);
  if (error) {
    std::error_code cleanup_error;
    std::filesystem::remove(temporary, cleanup_error);
    return false;
  }
  std::filesystem::rename(temporary, path, error);
  if (!error) return true;
  std::error_code cleanup_error;
  std::filesystem::remove(temporary, cleanup_error);
  return false;
}

FileStorage::Result FileStorage::write(
    bool secret, ModContext* context, const char* key, const void* data, std::size_t size) {
  if (!ready_ || context != context_ || !valid_key(secret, key) || (!data && size != 0))
    return Result::InvalidArgument;
  const std::size_t maximum = secret ? kMaxSecretValue : kMaxPersistentValue;
  if (size > maximum) return Result::TooLarge;
  return write_file(path_for(secret, key), data, size)
             ? Result::Ok
             : Result::IoError;
}

FileStorage::Result FileStorage::remove(bool secret, ModContext* context, const char* key) {
  if (!ready_ || context != context_ || !valid_key(secret, key))
    return Result::InvalidArgument;
  std::error_code error;
  const bool removed = std::filesystem::remove(path_for(secret, key), error);
  if (error) return Result::IoError;
  if (!removed) return Result::NotFound;
  return Result::Ok;
}

void FileStorage::wipe(void* data, std::size_t size) const noexcept {
  volatile unsigned char* bytes = static_cast<volatile unsigned char*>(data);
  while (bytes && size--) *bytes++ = 0;
}

PersistentStorageResult FileStorage::persistent_read(
    ModContext* context, const char* key, ResourceBuffer* out) {
  if (!active_) return PERSISTENT_STORAGE_IO_ERROR;
  switch (active_->read(false, context, key, out)) {
    case Result::Ok: return PERSISTENT_STORAGE_OK;
    case Result::NotFound: return PERSISTENT_STORAGE_NOT_FOUND;
    case Result::InvalidArgument: return PERSISTENT_STORAGE_INVALID_ARGUMENT;
    case Result::TooLarge: return PERSISTENT_STORAGE_TOO_LARGE;
    case Result::Corrupt: return PERSISTENT_STORAGE_CORRUPT;
    case Result::IoError: return PERSISTENT_STORAGE_IO_ERROR;
  }
  return PERSISTENT_STORAGE_IO_ERROR;
}

void FileStorage::persistent_free(ModContext* context, ResourceBuffer* buffer) {
  if (active_) active_->release(context, buffer);
}

PersistentStorageResult FileStorage::persistent_write(
    ModContext* context, const char* key, const void* data, std::size_t size) {
  if (!active_) return PERSISTENT_STORAGE_IO_ERROR;
  switch (active_->write(false, context, key, data, size)) {
    case Result::Ok: return PERSISTENT_STORAGE_OK;
    case Result::NotFound: return PERSISTENT_STORAGE_NOT_FOUND;
    case Result::InvalidArgument: return PERSISTENT_STORAGE_INVALID_ARGUMENT;
    case Result::TooLarge: return PERSISTENT_STORAGE_TOO_LARGE;
    case Result::Corrupt: return PERSISTENT_STORAGE_CORRUPT;
    case Result::IoError: return PERSISTENT_STORAGE_IO_ERROR;
  }
  return PERSISTENT_STORAGE_IO_ERROR;
}

PersistentStorageResult FileStorage::persistent_remove(ModContext* context, const char* key) {
  if (!active_) return PERSISTENT_STORAGE_IO_ERROR;
  switch (active_->remove(false, context, key)) {
    case Result::Ok: return PERSISTENT_STORAGE_OK;
    case Result::NotFound: return PERSISTENT_STORAGE_NOT_FOUND;
    case Result::InvalidArgument: return PERSISTENT_STORAGE_INVALID_ARGUMENT;
    case Result::TooLarge: return PERSISTENT_STORAGE_TOO_LARGE;
    case Result::Corrupt: return PERSISTENT_STORAGE_CORRUPT;
    case Result::IoError: return PERSISTENT_STORAGE_IO_ERROR;
  }
  return PERSISTENT_STORAGE_IO_ERROR;
}

SecretStorageResult FileStorage::secret_get(
    ModContext* context, const char* key, ResourceBuffer* out) {
  if (!active_) return SECRET_STORAGE_IO_ERROR;
  switch (active_->read(true, context, key, out)) {
    case Result::Ok: return SECRET_STORAGE_OK;
    case Result::NotFound: return SECRET_STORAGE_NOT_FOUND;
    case Result::InvalidArgument: return SECRET_STORAGE_INVALID_ARGUMENT;
    case Result::TooLarge: return SECRET_STORAGE_TOO_LARGE;
    case Result::Corrupt: return SECRET_STORAGE_CORRUPT;
    case Result::IoError: return SECRET_STORAGE_IO_ERROR;
  }
  return SECRET_STORAGE_IO_ERROR;
}

void FileStorage::secret_free(ModContext* context, ResourceBuffer* buffer) {
  if (active_) active_->release(context, buffer);
}

SecretStorageResult FileStorage::secret_put(
    ModContext* context, const char* key, const void* data, std::size_t size) {
  if (!active_) return SECRET_STORAGE_IO_ERROR;
  switch (active_->write(true, context, key, data, size)) {
    case Result::Ok: return SECRET_STORAGE_OK;
    case Result::NotFound: return SECRET_STORAGE_NOT_FOUND;
    case Result::InvalidArgument: return SECRET_STORAGE_INVALID_ARGUMENT;
    case Result::TooLarge: return SECRET_STORAGE_TOO_LARGE;
    case Result::Corrupt: return SECRET_STORAGE_CORRUPT;
    case Result::IoError: return SECRET_STORAGE_IO_ERROR;
  }
  return SECRET_STORAGE_IO_ERROR;
}

SecretStorageResult FileStorage::secret_remove(ModContext* context, const char* key) {
  if (!active_) return SECRET_STORAGE_IO_ERROR;
  switch (active_->remove(true, context, key)) {
    case Result::Ok: return SECRET_STORAGE_OK;
    case Result::NotFound: return SECRET_STORAGE_NOT_FOUND;
    case Result::InvalidArgument: return SECRET_STORAGE_INVALID_ARGUMENT;
    case Result::TooLarge: return SECRET_STORAGE_TOO_LARGE;
    case Result::Corrupt: return SECRET_STORAGE_CORRUPT;
    case Result::IoError: return SECRET_STORAGE_IO_ERROR;
  }
  return SECRET_STORAGE_IO_ERROR;
}

}  // namespace dusk::ra::core
