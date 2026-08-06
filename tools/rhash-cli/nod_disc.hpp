#pragma once

#include <cstdint>
#include <string>

#include "logical_disc.hpp"

struct NodHandle;

namespace dusk::rhash {

class NodLogicalDisc {
 public:
  NodLogicalDisc() = default;
  NodLogicalDisc(const NodLogicalDisc&) = delete;
  NodLogicalDisc& operator=(const NodLogicalDisc&) = delete;
  NodLogicalDisc(NodLogicalDisc&& other) noexcept;
  NodLogicalDisc& operator=(NodLogicalDisc&& other) noexcept;
  ~NodLogicalDisc();

  static bool open(const std::string& input, NodLogicalDisc& out, std::string& disc_id);
  ra::disc::LogicalDiscView view();

 private:
  static bool read_at(void* context, std::uint64_t offset, std::uint8_t* out, std::size_t bytes);

  NodHandle* handle_ = nullptr;
  std::uint64_t size_ = 0;
};

}  // namespace dusk::rhash
