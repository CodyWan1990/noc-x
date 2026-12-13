#include "compositors/compositor_detect.h"

#include <cstdlib>
#include <string>

namespace compositors {

  namespace {

    std::string buildEnvHint() {
      constexpr const char* vars[] = {"XDG_CURRENT_DESKTOP", "XDG_SESSION_DESKTOP", "DESKTOP_SESSION"};
      std::string hint;
      for (const char* var : vars) {
        const char* value = std::getenv(var);
        if (value == nullptr || value[0] == '\0') {
          continue;
        }
        if (!hint.empty()) {
          hint += ':';
        }
        hint += value;
      }
      return hint;
    }

  } // namespace

  CompositorKind detect() { return CompositorKind::Bspwm; }

  std::string_view name(CompositorKind kind) { return kind == CompositorKind::Bspwm ? "bspwm" : "Unknown"; }

  std::string_view id(CompositorKind kind) { return kind == CompositorKind::Bspwm ? "bspwm" : "unknown"; }

  std::string_view envHint() {
    static const std::string cached = buildEnvHint();
    return cached;
  }

} // namespace compositors
