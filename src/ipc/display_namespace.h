#pragma once

#include <cstdint>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>

namespace noctalia::ipc {

  inline std::string_view envValue(const char* name) {
    const char* value = std::getenv(name);
    return value == nullptr ? std::string_view{} : std::string_view(value);
  }

  constexpr std::uint64_t x11DisplayKey(std::string_view display) {
    if (display.starts_with("unix:")) {
      display.remove_prefix(4);
    } else if (display.starts_with("unix/:")) {
      display.remove_prefix(5);
    }
    if (display.ends_with(".0") && display.contains(':')) {
      display.remove_suffix(2);
    }

    // Keep host-qualified DISPLAY names within the Unix socket path limit.
    std::uint64_t key = 14695981039346656037ULL;
    for (const char byte : display) {
      key = (key ^ static_cast<unsigned char>(byte)) * 1099511628211ULL;
    }
    return key;
  }

  inline std::string displayFileStem(std::string_view prefix) {
    const auto display = envValue("DISPLAY");
    return display.empty() ? std::string{} : std::format("{}.x11-{:016x}", prefix, x11DisplayKey(display));
  }

  inline std::string ipcSocketPath() {
    const auto runtime = envValue("XDG_RUNTIME_DIR");
    const auto stem = displayFileStem("noctalia");
    return runtime.empty() || stem.empty() ? std::string{} : std::format("{}/{}.sock", runtime, stem);
  }

  static_assert(x11DisplayKey(":9") == x11DisplayKey("unix/:9.0"));
  static_assert(x11DisplayKey(":9") != x11DisplayKey(":10"));
  static_assert(x11DisplayKey(":9") != x11DisplayKey(":9.1"));

} // namespace noctalia::ipc
