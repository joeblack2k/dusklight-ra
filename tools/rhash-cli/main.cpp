#include "nod_disc.hpp"

#include <fstream>
#include <iostream>
#include <string>
#include <sys/stat.h>

namespace {

constexpr char kSchema[] = "dusk.rhash-cli.v1";
constexpr char kExpectedId[] = "GZ2E01";
constexpr char kExpectedHash[] = "0d02d0c796d09d6df9109ffba0dca877";

enum class ExitCode : int {
  kSupported = 0,
  kExpectedUnknownHash = 2,
  kOtherGame = 3,
  kFailure = 4,
  kArguments = 64,
};

void emit_json(const std::string* disc_id, const std::string* hash, bool supported) {
  std::cout << "{\"schema\":\"" << kSchema << "\",\"console\":\"GameCube\",\"disc_id\":";
  if (disc_id) std::cout << '"' << *disc_id << '"'; else std::cout << "null";
  std::cout << ",\"ra_hash\":";
  if (hash) std::cout << '"' << *hash << '"'; else std::cout << "null";
  std::cout << ",\"supported\":" << (supported ? "true" : "false") << "}\n";
}

ExitCode fail(ExitCode code, const char* category) {
  emit_json(nullptr, nullptr, false);
  std::cerr << "rhash-cli: " << category << '\n';
  return code;
}

bool read_private_path(const std::string& filename, std::string& path) {
  struct stat metadata {};
  if (stat(filename.c_str(), &metadata) != 0 || !S_ISREG(metadata.st_mode) ||
      (metadata.st_mode & 0077) != 0 || metadata.st_size < 1 || metadata.st_size > 4097) {
    return false;
  }

  std::ifstream input(filename, std::ios::binary);
  if (!input) return false;
  path.assign(std::istreambuf_iterator<char>(input), {});
  if (!input.eof() || path.size() > 4096) return false;
  if (!path.empty() && path.back() == '\n') path.pop_back();
  if (!path.empty() && path.back() == '\r') path.pop_back();
  return !path.empty() && path.find('\0') == std::string::npos &&
         path.find('\n') == std::string::npos;
}

}  // namespace

int main(int argc, char** argv) {
  std::string input;
  bool gamecube = false;
  bool has_input = false;

  for (int index = 1; index < argc; ++index) {
    const std::string argument = argv[index];
    if (argument == "--console" && index + 1 < argc && !gamecube) {
      gamecube = std::string(argv[++index]) == "gamecube";
    } else if (argument == "--input" && index + 1 < argc && !has_input) {
      input = argv[++index];
      has_input = true;
    } else if (argument == "--input-path-file" && index + 1 < argc && !has_input) {
      has_input = read_private_path(argv[++index], input);
    } else {
      return static_cast<int>(fail(ExitCode::kArguments, "args"));
    }
  }

  if (!gamecube || !has_input) return static_cast<int>(fail(ExitCode::kArguments, "args"));

  dusk::rhash::NodLogicalDisc disc;
  std::string disc_id;
  if (!dusk::rhash::NodLogicalDisc::open(input, disc, disc_id))
    return static_cast<int>(fail(ExitCode::kFailure, "input"));

  char raw_hash[33] = {};
  if (!dusk::ra::disc::hash_gamecube(disc.view(), raw_hash))
    return static_cast<int>(fail(ExitCode::kFailure, "hash"));

  const std::string hash(raw_hash);
  const bool supported = disc_id == kExpectedId && hash == kExpectedHash;
  emit_json(&disc_id, &hash, supported);
  if (supported) return static_cast<int>(ExitCode::kSupported);
  return disc_id == kExpectedId ? static_cast<int>(ExitCode::kExpectedUnknownHash)
                                : static_cast<int>(ExitCode::kOtherGame);
}
