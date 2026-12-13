#pragma once

#include "capture/screenshot_image.h"

#include <functional>
#include <optional>
#include <string>

class ScreenshotCapture {
public:
  using CompletionCallback = std::function<void(std::optional<capture::ScreenshotImage>, std::string error)>;

  explicit ScreenshotCapture(DisplayConnection& displayConnection) : m_displayConnection(displayConnection) {}

  bool available() const noexcept;

  void capture(
      capture::OutputId output, std::optional<LogicalRect> region, bool showCursor, bool retainCursor,
      const CompletionCallback& onComplete
  );

private:
  DisplayConnection& m_displayConnection;
};
