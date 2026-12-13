#pragma once

#include "system/window_state.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct ActiveToplevel {
  std::string title;
  std::string appId;
  std::string identifier;
};

struct ToplevelIconPixels {
  std::vector<std::uint8_t> rgba;
  int width = 0;
  int height = 0;
  std::uint64_t serial = 0;
};

struct ToplevelInfo {
  std::string title;
  std::string appId;
  std::string identifier;
  std::uint64_t order = 0;
  // True when the compositor announced the output(s) this toplevel sits on.
  bool outputAnnounced = false;
  // True when `identifier` is an exact compositor-assigned window ID suitable
  // for direct focus/close actions and stable taskbar identity.
  bool exactIdentity = false;
  std::string iconName;
  std::shared_ptr<const ToplevelIconPixels> iconPixels;
  std::optional<WindowMinimizeState> minimizeState;
};
