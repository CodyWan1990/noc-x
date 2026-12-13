#pragma once

#include "core/input/key_modifiers.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <vector>

struct SurfaceHandle;

struct PointerEvent {
  enum class Type : std::uint8_t { Enter, Leave, Motion, Button, Axis };
  Type type;
  std::uint32_t serial = 0;
  SurfaceHandle* surface = nullptr;
  double sx = 0.0;
  double sy = 0.0;
  std::uint32_t time = 0;
  std::uint32_t button = 0;
  bool pressed = false;
  std::uint32_t axis = 0;
  std::uint32_t axisSource = 0;
  double axisValue = 0.0;
  std::int32_t axisDiscrete = 0;
  std::int32_t axisValue120 = 0;
  float axisLines = 0.0F;
  std::uint32_t axisGestureSerial = 0;
  bool touch = false;
};

struct KeyboardEvent {
  std::uint32_t sym = 0;       // XKB keysym
  std::uint32_t utf32 = 0;     // Unicode codepoint (0 for non-printable keys)
  std::uint32_t key = 0;       // raw Linux keycode
  std::uint32_t modifiers = 0; // KeyMod bitmask
  bool pressed = false;
  bool preedit = false; // dead key preview (composing in progress)
  bool repeat = false;  // synthesized by client-side key repeat, not a fresh press
};

class InputSeat {
public:
  enum class InputSource : std::uint8_t {
    None,
    Pointer,
    Keyboard,
    Touch,
  };

  struct LockKeysState {
    bool capsLock = false;
    bool numLock = false;
    bool scrollLock = false;

    bool operator==(const LockKeysState&) const = default;
  };
};
