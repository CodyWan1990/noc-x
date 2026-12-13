#pragma once

#include "capture/screencopy_capture.h"

#include <optional>
#include <span>

namespace capture {
  std::optional<ScreencopyImage> makeToplevelThumbnail(
      std::span<const std::uint8_t> pixels, int width, int height, std::uint32_t format, int maxWidth, int maxHeight,
      std::int32_t transform
  );
}
