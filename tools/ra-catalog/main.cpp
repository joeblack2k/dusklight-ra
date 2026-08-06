#include "catalog.hpp"

#include <sys/resource.h>
#include <sys/stat.h>

#include <cstring>
#include <filesystem>
#include <iostream>

namespace {

const char* safe_error_category(const std::exception& error) {
  static constexpr const char* kAllowed[] = {
      "credential", "transport", "request", "response",
      "catalog", "output", "output-cleanup",
  };
  for (const char* category : kAllowed)
    if (std::strcmp(error.what(), category) == 0)
      return category;
  return "internal";
}

}  // namespace

int main(int argc, char**) {
  umask(077);
  const rlimit no_core {0, 0};
  setrlimit(RLIMIT_CORE, &no_core);
  if (argc != 1) {
    std::cerr << "ra-catalog: internal\n";
    return 64;
  }
  try {
    const std::filesystem::path root = std::filesystem::current_path();
    dusk::ra_catalog::FixedCredentialSource credentials(root / "docs/ra.md");
    dusk::ra_catalog::NativeCurlTransport transport;
    dusk::ra_catalog::sync_catalog(credentials, transport, root);
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "ra-catalog: " << safe_error_category(error) << "\n";
    return 1;
  } catch (...) {
    std::cerr << "ra-catalog: internal\n";
    return 1;
  }
}
