#include "logical_disc.hpp"

#include <cstdio>
#include <cstring>
#include <limits>

extern "C" {
#include "rc_consoles.h"
#include "rc_hash.h"
}

namespace dusk::ra::disc {
namespace {

struct Invocation {
  const LogicalDiscView& disc;
  std::uint64_t position = 0;
  bool failed = false;
};

thread_local Invocation* active_invocation = nullptr;

class ScopedInvocation {
 public:
  explicit ScopedInvocation(Invocation& invocation) : previous_(active_invocation) {
    active_invocation = &invocation;
  }

  ~ScopedInvocation() { active_invocation = previous_; }

 private:
  Invocation* previous_;
};

bool set_position(Invocation& invocation, std::int64_t offset, int origin) {
  std::uint64_t base = 0;
  switch (origin) {
    case SEEK_SET: break;
    case SEEK_CUR: base = invocation.position; break;
    case SEEK_END: base = invocation.disc.logical_size; break;
    default:
      invocation.failed = true;
      return false;
  }

  if (offset < 0) {
    const std::uint64_t magnitude = static_cast<std::uint64_t>(-(offset + 1)) + 1;
    if (magnitude > base) {
      invocation.failed = true;
      return false;
    }
    invocation.position = base - magnitude;
  } else {
    const std::uint64_t positive = static_cast<std::uint64_t>(offset);
    if (positive > invocation.disc.logical_size - base) {
      invocation.failed = true;
      return false;
    }
    invocation.position = base + positive;
  }
  return true;
}

void* RC_CCONV open_file(const char*) {
  return active_invocation && !active_invocation->failed ? active_invocation : nullptr;
}

void RC_CCONV seek_file(void* handle, std::int64_t offset, int origin) {
  auto* invocation = static_cast<Invocation*>(handle);
  if (!invocation || invocation != active_invocation || invocation->failed) return;
  set_position(*invocation, offset, origin);
}

std::int64_t RC_CCONV tell_file(void* handle) {
  auto* invocation = static_cast<Invocation*>(handle);
  if (!invocation || invocation != active_invocation || invocation->failed ||
      invocation->position > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
    if (invocation) invocation->failed = true;
    return -1;
  }
  return static_cast<std::int64_t>(invocation->position);
}

std::size_t RC_CCONV read_file(void* handle, void* out, std::size_t bytes) {
  auto* invocation = static_cast<Invocation*>(handle);
  const bool valid = invocation && invocation == active_invocation && !invocation->failed && out &&
                     bytes <= invocation->disc.logical_size - invocation->position &&
                     invocation->disc.read_at(invocation->disc.context, invocation->position,
                                               static_cast<std::uint8_t*>(out), bytes);
  if (!valid) {
    if (out && bytes) std::memset(out, 0, bytes);
    if (invocation) invocation->failed = true;
    return 0;
  }
  invocation->position += bytes;
  return bytes;
}

void RC_CCONV close_file(void*) {}

}  // namespace

bool hash_gamecube(const LogicalDiscView& disc, char out_hash[33]) {
  if (!disc.context || !disc.read_at || !out_hash) return false;

  Invocation invocation{disc};
  ScopedInvocation scoped(invocation);
  rc_hash_iterator_t iterator;
  rc_hash_initialize_iterator(&iterator, "logical-disc", nullptr, 0);
  iterator.callbacks.filereader.open = open_file;
  iterator.callbacks.filereader.seek = seek_file;
  iterator.callbacks.filereader.tell = tell_file;
  iterator.callbacks.filereader.read = read_file;
  iterator.callbacks.filereader.close = close_file;

  char generated[33] = {};
  const bool generated_hash =
      rc_hash_generate(generated, RC_CONSOLE_GAMECUBE, &iterator) != 0;
  rc_hash_destroy_iterator(&iterator);
  if (!generated_hash || invocation.failed) return false;

  std::memcpy(out_hash, generated, sizeof(generated));
  return true;
}

}  // namespace dusk::ra::disc
