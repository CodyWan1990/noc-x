#pragma once

#include <cstdint>

struct ScreencopyImage;

namespace screencopy {

  void orientCaptureForTransform(ScreencopyImage& image, std::int32_t transform);

  void transformCapture(ScreencopyImage& image, std::int32_t transform);

} // namespace screencopy
