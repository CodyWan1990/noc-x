#pragma once

#include "core/timer_manager.h"
#include "display/surface.h"
#include "x11/x11_connection.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class GlSharedContext;
struct DisplayOutput;
struct PointerEvent;
struct KeyboardEvent;
struct OutputHandle;

enum class SurfaceLayer : std::uint32_t {
  Background = 0,
  Bottom = 1,
  Top = 2,
  Overlay = 3,
};

enum class SurfaceKeyboard : std::uint32_t {
  None = 0,
  Exclusive = 1,
  OnDemand = 2,
};

SurfaceLayer surfaceLayerFromConfig(std::string_view layer);

namespace SurfaceAnchor {
  inline constexpr std::uint32_t Top = 1;
  inline constexpr std::uint32_t Bottom = 2;
  inline constexpr std::uint32_t Left = 4;
  inline constexpr std::uint32_t Right = 8;
} // namespace SurfaceAnchor

struct LayerSurfaceConfig {
  std::string nameSpace = "noctalia";
  SurfaceLayer layer = SurfaceLayer::Top;
  std::uint32_t anchor = 0;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::int32_t exclusiveZone = 0;
  std::int32_t marginTop = 0;
  std::int32_t marginRight = 0;
  std::int32_t marginBottom = 0;
  std::int32_t marginLeft = 0;
  SurfaceKeyboard keyboard = SurfaceKeyboard::None;
  bool retryKeyboardGrab = false;
  std::uint32_t defaultWidth = 1920;
  std::uint32_t defaultHeight = 0;
  bool prewarmBlur = false;
};

class LayerSurface : public DisplaySurface {
public:
  LayerSurface(DisplayConnection& connection, LayerSurfaceConfig config);
  ~LayerSurface() override;

  bool initialize();
  bool initialize(OutputHandle* output);
  bool initialize(const DisplayOutput& output, std::function<void(const PointerEvent&)> input = {});
  void syncOutput(const DisplayOutput& output);
  bool initializeX11(
      x11::Connection& connection, const GlSharedContext& egl, const x11::Output& output,
      std::function<void(const PointerEvent&)> input, x11::WindowRole role = x11::WindowRole::Dock
  );
  bool grabX11Input(bool pointer, std::function<void(const KeyboardEvent&)> keyboard, bool ownerPointerEvents = true);
  void releaseX11Input();
  bool x11ContainsInputPoint(double x, double y) const;
  x11::Geometry x11Geometry() const;
  void setBoundingRegion(const std::vector<InputRect>& rects);
  void setInputRegion(const std::vector<InputRect>& rects) override;

  // Requests a new surface size from the compositor. The compositor will
  // respond with a configure event, which triggers the configure callback.
  void requestSize(std::uint32_t width, std::uint32_t height);
  // Re-anchors the surface and sets its requested size in one commit. A 0 extent must be paired
  // with anchors on both edges of that axis, as layer surface requires.
  void setAnchorAndSize(std::uint32_t anchor, std::uint32_t width, std::uint32_t height);
  void setLayer(SurfaceLayer layer);
  void setMargins(std::int32_t top, std::int32_t right, std::int32_t bottom, std::int32_t left);
  void setExclusiveZone(std::int32_t exclusiveZone);
  void setClickThrough(bool clickThrough);
  void setKeyboardInteractivity(SurfaceKeyboard mode);
  void setClosedCallback(std::function<void()> callback);
  // Asks the compositor to blur what lies behind rects (surface-local) when it supports blur. Empty rects mean no
  // blur while the shell keeps owning it, so compositor blur rules stay out.
  void setBlurRegion(const std::vector<InputRect>& rects);
  // Gives blur back to the compositor: its blur rules apply to the surface again. Only for compositor blur turned off.
  void releaseBlurEffect();
  // True when any rect covers at least one pixel of a `width` x `height` surface.
  // Rects are surface-local, so they may legitimately sit partly or fully outside.
  static bool regionIntersectsBounds(const std::vector<InputRect>& rects, std::uint32_t width, std::uint32_t height);
  SurfaceKeyboard keyboardInteractivity() const noexcept { return m_config.keyboard; }
  std::uint32_t anchor() const noexcept { return m_config.anchor; }
  std::int32_t marginTop() const noexcept { return m_config.marginTop; }
  std::int32_t marginRight() const noexcept { return m_config.marginRight; }
  std::int32_t marginBottom() const noexcept { return m_config.marginBottom; }
  std::int32_t marginLeft() const noexcept { return m_config.marginLeft; }

private:
  void applyInputRegion();
  void updateX11Geometry();
  void updateX11Strut();
  [[nodiscard]] bool usesDockStacking() const;
  void handleX11Event(const _XEvent& event);

  x11::Connection* m_x11 = nullptr;
  x11::WindowId m_window = 0;
  x11::WindowRole m_x11Role = x11::WindowRole::Dock;
  x11::Geometry m_x11OutputGeometry;
  std::function<void(const PointerEvent&)> m_x11Input;
  std::function<void(const KeyboardEvent&)> m_x11Keyboard;
  Timer m_keyboardGrabRetry;
  std::optional<std::vector<InputRect>> m_x11InputRegion;

  LayerSurfaceConfig m_config;
  std::function<void()> m_closedCallback;
  bool m_clickThrough = false;
};
