#include "capture/toplevel_thumbnail_capture.h"

#include "capture/screencopy_util.h"
#include "core/display_types.h"
#include "render/core/image_resize.h"

#include <limits>
#include <new>
#include <utility>

namespace {
  int formatPreference(std::uint32_t format) {
    switch (format) {
    case PixelFormat::ARGB8888:
      return 4;
    case PixelFormat::ABGR8888:
      return 3;
    case PixelFormat::XRGB8888:
      return 2;
    case PixelFormat::XBGR8888:
      return 1;
    default:
      return 0;
    }
  }

  // pixel names formats by little-endian word order, so ARGB8888 is B, G, R, A in memory.
  ResizeSourceLayout resizeLayoutFor(std::uint32_t format) noexcept {
    switch (format) {
    case PixelFormat::ARGB8888:
      return ResizeSourceLayout::BgraPremultiplied;
    case PixelFormat::XRGB8888:
      return ResizeSourceLayout::Bgrx;
    case PixelFormat::ABGR8888:
      return ResizeSourceLayout::RgbaPremultiplied;
    default:
      return ResizeSourceLayout::Rgbx;
    }
  }

  bool transformSwapsAxes(std::int32_t transform) noexcept {
    return transform == OutputTransform::Rotate90
        || transform == OutputTransform::Rotate270
        || transform == OutputTransform::Flipped90
        || transform == OutputTransform::Flipped270;
  }

} // namespace

std::optional<ScreencopyImage> capture::makeToplevelThumbnail(
    std::span<const std::uint8_t> pixels, int width, int height, std::uint32_t format, int maxWidth, int maxHeight,
    std::int32_t transform
) {
  if (width <= 0 || height <= 0 || maxWidth <= 0 || maxHeight <= 0 || formatPreference(format) == 0) {
    return std::nullopt;
  }
  const auto widthSize = static_cast<std::size_t>(width);
  const auto heightSize = static_cast<std::size_t>(height);
  if (widthSize > std::numeric_limits<std::size_t>::max() / 4U
      || heightSize > std::numeric_limits<std::size_t>::max() / (widthSize * 4U)
      || pixels.size() < widthSize * heightSize * 4U) {
    return std::nullopt;
  }

  const bool swapsAxes = transformSwapsAxes(transform);
  const ImageExtent oriented =
      fitImageWithin(swapsAxes ? height : width, swapsAxes ? width : height, maxWidth, maxHeight);
  ScreencopyImage image;
  image.width = swapsAxes ? oriented.height : oriented.width;
  image.height = swapsAxes ? oriented.width : oriented.height;
  image.rgba = resizeToRgba(pixels.data(), width, height, resizeLayoutFor(format), image.width, image.height);
  if (image.rgba.empty()) {
    return std::nullopt;
  }
  screencopy::orientCaptureForTransform(image, transform);
  return image;
}
