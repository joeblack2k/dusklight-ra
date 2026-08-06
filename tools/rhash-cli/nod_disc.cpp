#include "nod_disc.hpp"

#include <climits>
#include <cstring>
#include <utility>

extern "C" {
#include "nod.h"
}

namespace dusk::rhash {
namespace {

bool is_gamecube_magic(const NodDiscHeader& header) {
  static constexpr std::uint8_t magic[] = {0xC2, 0x33, 0x9F, 0x3D};
  return std::memcmp(header.gcn_magic, magic, sizeof(magic)) == 0;
}

bool is_disc_id(const std::string& value) {
  if (value.size() != 6) return false;
  for (const unsigned char byte : value) {
    if (!(byte >= 'A' && byte <= 'Z') && !(byte >= '0' && byte <= '9')) return false;
  }
  return true;
}

}  // namespace

NodLogicalDisc::NodLogicalDisc(NodLogicalDisc&& other) noexcept
    : handle_(std::exchange(other.handle_, nullptr)), size_(other.size_) {}

NodLogicalDisc& NodLogicalDisc::operator=(NodLogicalDisc&& other) noexcept {
  if (this != &other) {
    nod_free(handle_);
    handle_ = std::exchange(other.handle_, nullptr);
    size_ = other.size_;
  }
  return *this;
}

NodLogicalDisc::~NodLogicalDisc() { nod_free(handle_); }

bool NodLogicalDisc::open(const std::string& input, NodLogicalDisc& out, std::string& disc_id) {
  NodHandle* handle = nullptr;
  if (nod_disc_open(input.c_str(), nullptr, &handle) != NOD_RESULT_OK || !handle) return false;

  NodDiscHeader header{};
  const std::uint64_t size = nod_disc_size(handle);
  if (nod_disc_header(handle, &header) != NOD_RESULT_OK || !is_gamecube_magic(header) || size == 0) {
    nod_free(handle);
    return false;
  }

  std::string product_id(header.game_id, sizeof(header.game_id));
  if (!is_disc_id(product_id)) {
    nod_free(handle);
    return false;
  }

  out = NodLogicalDisc{};
  out.handle_ = handle;
  out.size_ = size;
  disc_id = std::move(product_id);
  return true;
}

ra::disc::LogicalDiscView NodLogicalDisc::view() {
  return {this, size_, read_at};
}

bool NodLogicalDisc::read_at(void* context, std::uint64_t offset, std::uint8_t* out, std::size_t bytes) {
  auto* disc = static_cast<NodLogicalDisc*>(context);
  if (!disc || !disc->handle_ || offset > disc->size_ || bytes > disc->size_ - offset ||
      offset > static_cast<std::uint64_t>(INT64_MAX)) {
    return false;
  }
  if (nod_seek(disc->handle_, static_cast<std::int64_t>(offset), 0) !=
      static_cast<std::int64_t>(offset)) {
    return false;
  }

  std::size_t remaining = bytes;
  while (remaining != 0) {
    const std::int64_t read = nod_read(disc->handle_, out, remaining);
    if (read <= 0 || static_cast<std::uint64_t>(read) > remaining) return false;
    out += read;
    remaining -= static_cast<std::size_t>(read);
  }
  return true;
}

}  // namespace dusk::rhash
