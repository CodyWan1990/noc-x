#pragma once

#include "capture/screenshot_image.h"
#include "x11/x11_connection.h"

namespace x11 {

  std::uint32_t focusedWindow(Connection& connection);
  std::optional<Geometry> windowGeometry(Connection& connection, std::uint32_t window);
  std::optional<ScreencopyImage> thumbnail(Connection& connection, std::uint32_t window, int width, int height);
  std::optional<capture::ScreenshotImage>
  captureScreen(Connection& connection, Geometry rect, bool cursor, bool retain);

} // namespace x11
