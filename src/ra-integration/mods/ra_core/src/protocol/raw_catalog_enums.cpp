#include "protocol/raw_catalog_enums.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace dusk::ra::core::protocol {
namespace {

constexpr std::size_t kMaxJsonDepth = 256;

bool json_space(unsigned char value) noexcept {
  return value == ' ' || value == '\n' || value == '\r' || value == '\t';
}

bool hex_value(char value, unsigned char& output) noexcept {
  if (value >= '0' && value <= '9') output = static_cast<unsigned char>(value - '0');
  else if (value >= 'a' && value <= 'f') output = static_cast<unsigned char>(value - 'a' + 10);
  else if (value >= 'A' && value <= 'F') output = static_cast<unsigned char>(value - 'A' + 10);
  else return false;
  return true;
}

class Reader {
 public:
  explicit Reader(std::string_view input) noexcept : input_(input) {}

  bool parse() {
    skip_space();
    if (!value()) return false;
    skip_space();
    return offset_ == input_.size();
  }

 private:
  class ContainerScope {
   public:
    explicit ContainerScope(std::size_t& depth) noexcept : depth_(depth) { ++depth_; }
    ~ContainerScope() { --depth_; }

   private:
    std::size_t& depth_;
  };

  void skip_space() noexcept {
    while (offset_ < input_.size() &&
           json_space(static_cast<unsigned char>(input_[offset_])))
      ++offset_;
  }

  bool string(std::string* output = nullptr, bool* had_escape = nullptr) {
    if (had_escape) *had_escape = false;
    if (offset_ >= input_.size() || input_[offset_++] != '"') return false;
    while (offset_ < input_.size()) {
      const unsigned char character = static_cast<unsigned char>(input_[offset_++]);
      if (character == '"') return true;
      if (character < 0x20) return false;
      if (character != '\\') {
        if (output) output->push_back(static_cast<char>(character));
        continue;
      }
      if (offset_ == input_.size()) return false;
      const char escaped = input_[offset_++];
      if (had_escape) *had_escape = true;
      if (escaped == 'u') {
        if (input_.size() - offset_ < 4) return false;
        unsigned char digits[4]{};
        for (std::size_t index = 0; index < 4; ++index)
          if (!hex_value(input_[offset_ + index], digits[index])) return false;
        offset_ += 4;
        if ((digits[0] | digits[1] | digits[2] | digits[3]) == 0) return false;
        if (output) output->push_back('?');
      } else if (escaped == '"' || escaped == '\\' || escaped == '/' || escaped == 'b' ||
                 escaped == 'f' || escaped == 'n' || escaped == 'r' || escaped == 't') {
        if (output) {
          if (escaped == 'n') output->push_back('\n');
          else if (escaped == 'r') output->push_back('\r');
          else if (escaped == 't') output->push_back('\t');
          else if (escaped == 'b') output->push_back('\b');
          else if (escaped == 'f') output->push_back('\f');
          else output->push_back(escaped);
        }
      } else {
        return false;
      }
    }
    return false;
  }

  bool number(std::uint32_t* output = nullptr) noexcept {
    if (offset_ == input_.size() || input_[offset_] < '0' || input_[offset_] > '9') return false;
    if (input_[offset_] == '0' && offset_ + 1 < input_.size() &&
        input_[offset_ + 1] >= '0' && input_[offset_ + 1] <= '9')
      return false;
    std::uint64_t result = 0;
    do {
      result = result * 10U + static_cast<unsigned char>(input_[offset_] - '0');
      if (result > UINT32_MAX) return false;
      ++offset_;
    } while (offset_ < input_.size() && input_[offset_] >= '0' && input_[offset_] <= '9');
    if (output) *output = static_cast<std::uint32_t>(result);
    return true;
  }

  bool json_number() noexcept {
    if (offset_ == input_.size()) return false;
    if (input_[offset_] == '-') ++offset_;
    if (offset_ == input_.size()) return false;
    if (input_[offset_] == '0') {
      ++offset_;
    } else {
      if (input_[offset_] < '1' || input_[offset_] > '9') return false;
      do {
        ++offset_;
      } while (offset_ < input_.size() && input_[offset_] >= '0' && input_[offset_] <= '9');
    }
    if (offset_ < input_.size() && input_[offset_] == '.') {
      ++offset_;
      const std::size_t fraction_start = offset_;
      while (offset_ < input_.size() && input_[offset_] >= '0' && input_[offset_] <= '9')
        ++offset_;
      if (offset_ == fraction_start) return false;
    }
    if (offset_ < input_.size() && (input_[offset_] == 'e' || input_[offset_] == 'E')) {
      ++offset_;
      if (offset_ < input_.size() && (input_[offset_] == '+' || input_[offset_] == '-')) ++offset_;
      const std::size_t exponent_start = offset_;
      while (offset_ < input_.size() && input_[offset_] >= '0' && input_[offset_] <= '9')
        ++offset_;
      if (offset_ == exponent_start) return false;
    }
    return true;
  }

  bool literal(std::string_view expected) noexcept {
    if (input_.substr(offset_, expected.size()) != expected) return false;
    offset_ += expected.size();
    return true;
  }

  bool object() {
    if (offset_ == input_.size() || input_[offset_] != '{' || depth_ == kMaxJsonDepth)
      return false;
    ++offset_;
    ContainerScope scope(depth_);
    skip_space();
    bool has_set_id = false;
    bool has_flags = false;
    bool has_type = false;
    bool closed = false;
    std::uint32_t flags = 0;
    std::string type;
    if (offset_ < input_.size() && input_[offset_] == '}') {
      ++offset_;
      return true;
    }
    while (offset_ < input_.size()) {
      std::string key;
      bool key_had_escape = false;
      if (!string(&key, &key_had_escape) || key_had_escape) return false;
      skip_space();
      if (offset_ == input_.size() || input_[offset_++] != ':') return false;
      skip_space();
      if (key == "AchievementSetId") {
        std::uint32_t ignored = 0;
        if (has_set_id || !number(&ignored)) return false;
        has_set_id = true;
      } else if (key == "Flags") {
        if (has_flags || !number(&flags)) return false;
        has_flags = true;
      } else if (key == "Type") {
        if (has_type) return false;
        if (input_.substr(offset_, 4) == "null") {
          if (!literal("null")) return false;
        } else if (!string(&type)) {
          return false;
        }
        has_type = true;
      } else if (!value()) {
        return false;
      }
      skip_space();
      if (offset_ == input_.size()) return false;
      if (input_[offset_] == '}') {
        ++offset_;
        closed = true;
        break;
      }
      if (input_[offset_++] != ',') return false;
      skip_space();
    }
    if (!closed) return false;
    if (has_set_id &&
        (!has_type || (type != "core" && type != "bonus" && type != "specialty" &&
                       type != "exclusive")))
      return false;
    if (has_flags &&
        ((flags != 3 && flags != 5) ||
         (has_type && type != "" && type != "progression" && type != "missable" &&
          type != "win_condition")))
      return false;
    return true;
  }

  bool array() {
    if (offset_ == input_.size() || input_[offset_] != '[' || depth_ == kMaxJsonDepth)
      return false;
    ++offset_;
    ContainerScope scope(depth_);
    skip_space();
    if (offset_ < input_.size() && input_[offset_] == ']') {
      ++offset_;
      return true;
    }
    while (offset_ < input_.size()) {
      if (!value()) return false;
      skip_space();
      if (offset_ == input_.size()) return false;
      if (input_[offset_] == ']') {
        ++offset_;
        return true;
      }
      if (input_[offset_++] != ',') return false;
      skip_space();
    }
    return false;
  }

  bool value() {
    if (offset_ == input_.size()) return false;
    switch (input_[offset_]) {
      case '{': return object();
      case '[': return array();
      case '"': return string();
      case 't': return literal("true");
      case 'f': return literal("false");
      case 'n': return literal("null");
      default: return json_number();
    }
  }

  std::string_view input_;
  std::size_t offset_ = 0;
  std::size_t depth_ = 0;
};

}  // namespace

bool valid_raw_catalog_enums(std::string_view json) noexcept {
  if (json.empty() || json.size() > kMaxCatalogResponseBytes) return false;
  try {
    return Reader(json).parse();
  } catch (...) {
    return false;
  }
}

}  // namespace dusk::ra::core::protocol
