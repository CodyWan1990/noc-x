#pragma once

#include "capture/screencopy_capture.h"

namespace capture {
  struct CapturedCursor {
    bool visible = false;
    ScreencopyImage image;
    std::uint32_t transform = 0;
    // Hotspot position in transformed whole-output buffer pixels.
    int x = 0;
    int y = 0;
    // Offset in raw cursor-buffer pixels, effective at this image's ready event.
    int hotspotX = 0;
    int hotspotY = 0;
  };
} // namespace capture
