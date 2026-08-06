#include "catalog.hpp"

#include <sys/resource.h>
#include <sys/stat.h>

#include <filesystem>
#include <iostream>

int main(int argc, char**) {
  umask(077);
  const rlimit no_core {0, 0};
  setrlimit(RLIMIT_CORE, &no_core);
  if (argc != 1) {
    std::cerr << "ra-catalog: args\n";
    return 64;
  }
  try {
    const std::filesystem::path root = std::filesystem::current_path();
    dusk::ra_catalog::FixedCredentialSource credentials(root / "docs/ra.md");
    dusk::ra_catalog::NativeCurlTransport transport;
    dusk::ra_catalog::sync_catalog(credentials, transport, root);
    return 0;
  } catch (...) {
    std::cerr << "ra-catalog: failed\n";
    return 1;
  }
}
