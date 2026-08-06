#include "nod_disc.hpp"

#include <cerrno>
#include <fcntl.h>
#include <iostream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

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
  const int descriptor = open(filename.c_str(), O_RDONLY | O_NOFOLLOW);
  if (descriptor < 0) return false;

  struct stat metadata {};
  if (fstat(descriptor, &metadata) != 0 || !S_ISREG(metadata.st_mode) ||
      (metadata.st_mode & 07777) != 0600 || metadata.st_size < 1 || metadata.st_size > 4096) {
    close(descriptor);
    return false;
  }

  path.resize(static_cast<size_t>(metadata.st_size));
  size_t offset = 0;
  while (offset < path.size()) {
    const ssize_t count = read(descriptor, path.data() + offset, path.size() - offset);
    if (count > 0) {
      offset += static_cast<size_t>(count);
    } else if (count < 0 && errno == EINTR) {
      continue;
    } else {
      close(descriptor);
      return false;
    }
  }
  close(descriptor);
  return path.find('\0') == std::string::npos &&
         path.find('\n') == std::string::npos && path.find('\r') == std::string::npos;
}

}  // namespace

int main(int argc, char** argv) {
  std::string input;
  bool console_seen = false;
  bool input_seen = false;

  for (int index = 1; index < argc; ++index) {
    const std::string argument = argv[index];
    if (argument == "--console" && index + 1 < argc && !console_seen) {
      console_seen = true;
      if (std::string(argv[++index]) != "gamecube")
        return static_cast<int>(fail(ExitCode::kArguments, "args"));
    } else if (argument == "--input" && index + 1 < argc && !input_seen) {
      input = argv[++index];
      input_seen = true;
    } else if (argument == "--input-path-file" && index + 1 < argc && !input_seen) {
      input_seen = true;
      if (!read_private_path(argv[++index], input))
        return static_cast<int>(fail(ExitCode::kArguments, "args"));
    } else {
      return static_cast<int>(fail(ExitCode::kArguments, "args"));
    }
  }

  if (!console_seen || !input_seen) return static_cast<int>(fail(ExitCode::kArguments, "args"));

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
