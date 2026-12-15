#pragma once

#include "display/input_events.h"
#include "display/output_scale.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

struct OutputHandle;
struct SurfaceShadow;
class GlSharedContext;
namespace x11 {
  class Connection;
}

struct DisplayOutput {
  std::uint32_t name = 0;
  std::string interfaceName;
  std::string connectorName;
  std::string description;
  // Supplied by an output metadata extension (OutputHandle has no serial); empty otherwise.
  std::string make;
  std::string model;
  std::string serialNumber;
  std::uint32_t version = 0;
  OutputHandle* output = nullptr;
  std::int32_t scale = 1;
  std::int32_t width = 0;
  std::int32_t height = 0;
  std::int32_t logicalWidth = 0;
  std::int32_t logicalHeight = 0;
  std::int32_t logicalX = 0;
  std::int32_t logicalY = 0;
  std::int32_t transform = 0;
  // Transform from an output metadata extension, when it publishes one for this output.
  std::optional<std::int32_t> headTransform;
  bool done = false;
  bool x11 = false;

  bool hasSurfaceTarget() const noexcept { return x11 || output != nullptr; }
  // Fixed scale factor from an output metadata extension (0 == not reported).
  double headScaleFactor = 0.0;
  // Canonical published render scale as a /120 numerator (120 == 1.0). Resolved
  // from metadata scale, then mode/logical ratio, then integer OutputHandle.scale.
  std::int32_t configuredScaleNumerator = output_scale::kScaleNumeratorBase;

  float configuredScale() const noexcept {
    return static_cast<float>(configuredScaleNumerator) / static_cast<float>(output_scale::kScaleNumeratorBase);
  }

  std::int32_t effectiveTransform() const noexcept { return headTransform.value_or(transform); }

  std::int32_t effectiveLogicalWidth() const noexcept {
    if (logicalWidth > 0) {
      return logicalWidth;
    }
    if (width <= 0 || scale <= 0) {
      return 0;
    }
    const std::int32_t scaled = width / scale;
    return scaled > 0 ? scaled : 1;
  }

  std::int32_t effectiveLogicalHeight() const noexcept {
    if (logicalHeight > 0) {
      return logicalHeight;
    }
    if (height <= 0 || scale <= 0) {
      return 0;
    }
    const std::int32_t scaled = height / scale;
    return scaled > 0 ? scaled : 1;
  }

  // Logical length in buffer pixels at the configured (possibly fractional) scale.
  std::int32_t toPixels(float logical) const noexcept {
    return static_cast<std::int32_t>(std::ceil(logical * configuredScale()));
  }

  // Displayed (post-transform) pixel size: what a full-output wallpaper buffer covers.
  std::int32_t effectivePixelWidth() const noexcept { return toPixels(static_cast<float>(effectiveLogicalWidth())); }
  std::int32_t effectivePixelHeight() const noexcept { return toPixels(static_cast<float>(effectiveLogicalHeight())); }

  bool hasUsableGeometry() const noexcept { return effectiveLogicalWidth() > 0 && effectiveLogicalHeight() > 0; }
};

class DisplayConnection {
public:
  x11::Connection* x11Connection = nullptr;
  GlSharedContext* x11Egl = nullptr;
  std::function<void(std::uint32_t)> cursor;
  std::function<std::uint32_t()> modifiers;
  std::function<void(unsigned long, const SurfaceShadow&)> setWindowShadow;

  const std::vector<DisplayOutput>& outputs() const noexcept { return m_outputs; }
  void setX11Outputs(std::vector<DisplayOutput> outputs) { m_outputs = std::move(outputs); }
  const DisplayOutput* findOutputByHandle(OutputHandle* output) const {
    if (!output) {
      return nullptr;
    }
    const auto it = std::ranges::find(m_outputs, output, &DisplayOutput::output);
    return it != m_outputs.end() ? &*it : nullptr;
  }

  void recordInput(InputSeat::InputSource source, std::uint32_t serial, int x, int y) {
    m_source = source;
    m_serial = serial;
    if (source == InputSeat::InputSource::Pointer) {
      m_pointer = std::pair{x, y};
    }
  }
  void setCursorShape(std::uint32_t, std::uint32_t shape) {
    if (cursor) {
      cursor(shape);
    }
  }
  void hideCursor(std::uint32_t serial) { setCursorShape(serial, 0); }
  std::uint32_t keyboardModifiers() const noexcept { return modifiers ? modifiers() : 0; }
  InputSeat::InputSource lastInputSource() const noexcept { return m_source; }
  bool hasPointerPosition() const noexcept { return m_pointer.has_value(); }
  double lastPointerX() const noexcept { return m_pointer ? m_pointer->first : 0; }
  double lastPointerY() const noexcept { return m_pointer ? m_pointer->second : 0; }
  std::uint32_t lastInputSerial() const noexcept { return m_serial; }

  OutputHandle* lastPointerOutput() const noexcept { return m_pointerOutput; }
  SurfaceHandle* lastPointerSurface() const noexcept { return m_pointerSurface; }
  SurfaceHandle* lastKeyboardSurface() const noexcept { return m_keyboardSurface; }
  OutputHandle* outputForSurface(SurfaceHandle* surface) const noexcept {
    return surface && surface == m_pointerSurface ? m_pointerOutput : nullptr;
  }

protected:
  std::vector<DisplayOutput> m_outputs;

private:
  InputSeat::InputSource m_source = InputSeat::InputSource::None;
  std::uint32_t m_serial = 0;
  std::optional<std::pair<int, int>> m_pointer;
  OutputHandle* m_pointerOutput = nullptr;
  SurfaceHandle* m_pointerSurface = nullptr;
  SurfaceHandle* m_keyboardSurface = nullptr;
};
