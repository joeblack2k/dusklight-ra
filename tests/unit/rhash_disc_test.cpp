#include "logical_disc.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

constexpr char kExpectedHash[] = "5fa4d0b5b384bea0d124ccde519e5292";

struct Fixture {
  std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(0x5000);
  std::uint64_t logical_size = bytes.size();
  std::size_t available = bytes.size();
  bool fragmented = false;
  bool fail_reads = false;

  Fixture() {
    std::memcpy(bytes.data(), "GZ2E01", 6);
    bytes[0x1c] = 0xC2;
    bytes[0x1d] = 0x33;
    bytes[0x1e] = 0x9F;
    bytes[0x1f] = 0x3D;
    write_be32(0x420, 0x3000);
    write_be32(0x3000, 0x4000);
    write_be32(0x3090, 23);
    for (std::size_t index = 0; index < 23; ++index)
      bytes[0x4000 + index] = static_cast<std::uint8_t>(index * 17 + 3);
  }

  void write_be32(std::size_t offset, std::uint32_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value >> 24);
    bytes[offset + 1] = static_cast<std::uint8_t>(value >> 16);
    bytes[offset + 2] = static_cast<std::uint8_t>(value >> 8);
    bytes[offset + 3] = static_cast<std::uint8_t>(value);
  }

  static bool read_at(void* context, std::uint64_t offset, std::uint8_t* out, std::size_t count) {
    auto& fixture = *static_cast<Fixture*>(context);
    if (fixture.fail_reads || offset > fixture.available || count > fixture.available - offset)
      return false;
    for (std::size_t copied = 0; copied < count;) {
      const std::size_t chunk = fixture.fragmented ? std::min<std::size_t>(3, count - copied)
                                                   : count - copied;
      std::memcpy(out + copied, fixture.bytes.data() + offset + copied, chunk);
      copied += chunk;
    }
    return true;
  }

  dusk::ra::disc::LogicalDiscView view() {
    return {this, logical_size, read_at};
  }
};

bool hashes(Fixture& fixture, const char* expected) {
  std::array<char, 33> hash{};
  return dusk::ra::disc::hash_gamecube(fixture.view(), hash.data()) &&
         std::strcmp(hash.data(), expected) == 0;
}

}  // namespace

int main() {
  int failures = 0;

  Fixture exact;
  failures += !hashes(exact, kExpectedHash);

  Fixture fragmented;
  fragmented.fragmented = true;
  failures += !hashes(fragmented, kExpectedHash);

  Fixture seek_failure;
  seek_failure.logical_size = 0x1b;
  failures += hashes(seek_failure, kExpectedHash);

  Fixture read_failure;
  read_failure.fail_reads = true;
  failures += hashes(read_failure, kExpectedHash);

  Fixture short_eof;
  short_eof.available = 0x4000 + 22;
  failures += hashes(short_eof, kExpectedHash);

  return failures == 0 ? 0 : 1;
}
