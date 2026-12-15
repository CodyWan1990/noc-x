#pragma once

#include <cstddef>
#include <string>

namespace noctalia::launcher {

  inline constexpr std::size_t kMaxDmenuSessionBytes = 16 * 1024 * 1024;

  struct DmenuSocketPathResult {
    std::string path;
    std::string error;
  };

  DmenuSocketPathResult resolveDmenuSocketPath();

} // namespace noctalia::launcher
