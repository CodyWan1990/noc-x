#include "launcher/dmenu_socket_path.h"

#include "ipc/display_namespace.h"

#include <format>

namespace noctalia::launcher {

  DmenuSocketPathResult resolveDmenuSocketPath() {
    const auto runtime = ipc::envValue("XDG_RUNTIME_DIR");
    if (runtime.empty()) {
      return {.path = {}, .error = "XDG_RUNTIME_DIR is not set"};
    }

    const auto stem = ipc::displayFileStem("noctalia-dmenu");
    if (stem.empty()) {
      return {.path = {}, .error = "DISPLAY is not set"};
    }

    return {.path = std::format("{}/{}.sock", runtime, stem), .error = {}};
  }

} // namespace noctalia::launcher
