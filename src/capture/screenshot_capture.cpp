#include "capture/screenshot_capture.h"

#include "display_connection.h"
#include "x11/x11_capture.h"

#include <utility>

bool ScreenshotCapture::available() const noexcept { return m_displayConnection.x11Connection != nullptr; }

void ScreenshotCapture::capture(
    capture::OutputId output, std::optional<LogicalRect> region, bool showCursor, bool retainCursor,
    const CompletionCallback& onComplete
) {
  const auto* monitor = capture::findOutput(m_displayConnection, output);
  if (monitor == nullptr) {
    if (onComplete) {
      onComplete(std::nullopt, "output disconnected");
    }
    return;
  }
  if (auto* connection = m_displayConnection.x11Connection) {
    auto rect = region.value_or(LogicalRect{0, 0, monitor->logicalWidth, monitor->logicalHeight});
    auto image = x11::captureScreen(
        *connection, {monitor->logicalX + rect.x, monitor->logicalY + rect.y, rect.width, rect.height}, showCursor,
        retainCursor
    );
    if (onComplete) {
      const bool success = image.has_value();
      onComplete(std::move(image), success ? "" : "X11 capture failed");
    }
    return;
  }
  if (onComplete) {
    onComplete(std::nullopt, "X11 connection unavailable");
  }
}
