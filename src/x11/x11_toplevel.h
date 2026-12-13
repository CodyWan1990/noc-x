#pragma once

#include "display/surface.h"
#include "ui/controls/context_menu_popup.h"
#include "x11/x11_connection.h"

class GlSharedContext;

namespace x11 {

  struct ToplevelConfig {
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t minWidth;
    std::uint32_t minHeight;
    std::string title;
  };

  class Toplevel final : public DisplaySurface {
  public:
    explicit Toplevel(DisplayConnection& connection);
    ~Toplevel() override;

    void setInputRegion(const std::vector<InputRect>& rects) override { m_x11.setInputRegion(m_window, rects); }
    void setClosedCallback(std::function<void()> callback) { m_closedCallback = std::move(callback); }
    void setMinSize(std::uint32_t width, std::uint32_t height);
    bool open(
        const ToplevelConfig& config, const Geometry& output, std::function<void(const PointerEvent&)> pointer,
        std::function<void(const KeyboardEvent&)> keyboard
    );
    void focus() { m_x11.focusWindow(m_window); }
    void move() { m_x11.moveWindow(m_window); }
    ContextMenuSurfaceFactory menuFactory();

  private:
    Connection& m_x11;
    GlSharedContext& m_egl;
    WindowId m_window = 0;
    std::function<void()> m_closedCallback;
  };

  std::unique_ptr<Surface> createMenu(
      DisplayConnection& displayConnection, Connection& connection, GlSharedContext& egl, std::uint32_t width,
      std::uint32_t height, InputRect inputRect, std::function<void(const PointerEvent&, bool)> pointer,
      std::function<void(const KeyboardEvent&)> keyboard, int x, int y, int anchorHeight
  );

} // namespace x11
