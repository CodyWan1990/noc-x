#pragma once

#include <cstdint>

namespace CursorIcon {
  inline constexpr std::uint32_t Default = 1;
  inline constexpr std::uint32_t Pointer = 4;
  inline constexpr std::uint32_t Crosshair = 8;
  inline constexpr std::uint32_t Text = 9;
  inline constexpr std::uint32_t Move = 13;
  inline constexpr std::uint32_t Grab = 16;
  inline constexpr std::uint32_t Grabbing = 17;
  inline constexpr std::uint32_t EwResize = 26;
  inline constexpr std::uint32_t NsResize = 27;
  inline constexpr std::uint32_t NeswResize = 28;
  inline constexpr std::uint32_t NwseResize = 29;
  inline constexpr std::uint32_t AllScroll = 32;
} // namespace CursorIcon

namespace AxisSource {
  inline constexpr std::uint32_t Wheel = 0;
  inline constexpr std::uint32_t Finger = 1;
  inline constexpr std::uint32_t WheelTilt = 3;
} // namespace AxisSource

namespace PointerAxis {
  inline constexpr std::uint32_t VerticalScroll = 0;
  inline constexpr std::uint32_t HorizontalScroll = 1;
} // namespace PointerAxis

namespace PopupAnchor {
  inline constexpr std::uint32_t Center = 0;
  inline constexpr std::uint32_t Top = 1;
  inline constexpr std::uint32_t Bottom = 2;
  inline constexpr std::uint32_t Left = 3;
  inline constexpr std::uint32_t Right = 4;
  inline constexpr std::uint32_t TopLeft = 5;
  inline constexpr std::uint32_t TopRight = 7;
} // namespace PopupAnchor

namespace PopupGravity {
  inline constexpr std::uint32_t Center = 0;
  inline constexpr std::uint32_t Top = 1;
  inline constexpr std::uint32_t Bottom = 2;
  inline constexpr std::uint32_t Left = 3;
  inline constexpr std::uint32_t Right = 4;
  inline constexpr std::uint32_t BottomLeft = 6;
  inline constexpr std::uint32_t BottomRight = 8;
} // namespace PopupGravity

namespace PopupAdjustment {
  inline constexpr std::uint32_t SlideX = 1;
  inline constexpr std::uint32_t SlideY = 2;
  inline constexpr std::uint32_t FlipX = 4;
  inline constexpr std::uint32_t FlipY = 8;
} // namespace PopupAdjustment

namespace PixelFormat {
  inline constexpr std::uint32_t ARGB8888 = 0;
  inline constexpr std::uint32_t XRGB8888 = 1;
  inline constexpr std::uint32_t ABGR8888 = 0x34324241;
  inline constexpr std::uint32_t XBGR8888 = 0x34324258;
} // namespace PixelFormat

namespace OutputTransform {
  inline constexpr std::uint32_t Normal = 0;
  inline constexpr std::uint32_t Rotate90 = 1;
  inline constexpr std::uint32_t Rotate180 = 2;
  inline constexpr std::uint32_t Rotate270 = 3;
  inline constexpr std::uint32_t Flipped = 4;
  inline constexpr std::uint32_t Flipped90 = 5;
  inline constexpr std::uint32_t Flipped180 = 6;
  inline constexpr std::uint32_t Flipped270 = 7;
} // namespace OutputTransform
