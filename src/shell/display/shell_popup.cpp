#include "shell/display/shell_popup.h"

#include "display_connection.h"
#include "render/gl_shared_context.h"
#include "x11/x11_connection.h"
#include "x11/x11_toplevel.h"

#include <X11/Xlib.h>
#include <algorithm>

ShellPopup::~ShellPopup() {
  if (m_window) {
    destroySurface();
    m_connection.x11Connection->destroyWindow(m_window);
  }
}

bool ShellPopup::usesX11(DisplayConnection* connection) { return connection && connection->x11Connection; }

ContextMenuSurfaceFactory ShellPopup::menuFactory() {
  return [this](auto width, auto height, auto rect, auto anchor, auto pointer, auto keyboard) {
    const auto& shell = m_connection;
    return x11::createMenu(
        m_connection, *shell.x11Connection, *shell.x11Egl, width, height, rect, std::move(pointer), std::move(keyboard),
        m_x + anchor.x, m_y + anchor.y, anchor.height
    );
  };
}

bool ShellPopup::openX11(
    const PopupSurfaceConfig& config, Placement placement, std::function<void(const PointerEvent&)> pointer,
    std::function<void(const KeyboardEvent&)> keyboard, std::function<void()> dismiss, const ShellPopup* parent
) {
  const auto& shell = m_connection;
  auto& connection = *shell.x11Connection;
  const auto pos = connection.pointerPosition();
  EGLint visual = 0;
  if (!pos
      || !eglGetConfigAttrib(shell.x11Egl->display(), shell.x11Egl->config(), EGL_NATIVE_VISUAL_ID, &visual)
      || !visual) {
    return false;
  }
  const auto& outputs = connection.outputs();
  const auto monitor = std::ranges::find_if(outputs, [&](const auto& output) {
    const auto& g = output.geometry;
    return pos->first >= g.x && pos->first < g.x + g.width && pos->second >= g.y && pos->second < g.y + g.height;
  });
  const auto g = monitor == outputs.end() ? connection.screenGeometry() : monitor->geometry;
  const int w = std::clamp(static_cast<int>(config.width), 1, g.width);
  const int h = std::clamp(static_cast<int>(config.height), 1, g.height);
  m_x = pos->first;
  m_y = pos->second;
  if (placement == Placement::Dialog) {
    m_x = g.x + (g.width - w) / 2;
    m_y = g.y + (g.height - h) / 2;
  } else if (parent) {
    m_x = parent->m_x + static_cast<int>(parent->width());
    if (m_x + w > g.x + g.width) {
      m_x = parent->m_x - w;
    }
    m_y = parent->m_y + config.anchorY;
  } else {
    const int gap = placement == Placement::Tooltip ? 20 : 0;
    m_y += m_y + gap + h > g.y + g.height ? -gap - h : gap;
  }
  m_x = std::clamp(m_x, g.x, g.x + g.width - w);
  m_y = std::clamp(m_y, g.y, g.y + g.height - h);
  m_window = connection.createWindow(
      static_cast<unsigned long>(visual), {m_x, m_y, w, h}, x11::WindowRole::Popup,
      placement == Placement::Tooltip ? "noctalia-tooltip" : "noctalia-popup",
      [this, pointer = std::move(pointer), keyboard = std::move(keyboard),
       dismiss = std::move(dismiss)](const XEvent& event) {
        if (event.type == Expose) {
          requestRedraw();
        } else if (
            event.type == ButtonPress
            && dismiss
            && (event.xbutton.x < 0
                || event.xbutton.y < 0
                || event.xbutton.x >= static_cast<int>(width())
                || event.xbutton.y >= static_cast<int>(height()))
        ) {
          auto close = dismiss;
          close();
        } else {
          x11::dispatchInput(event, pointer, keyboard);
        }
      }
  );
  attachX11Window(m_window, &m_connection);
  if (placement == Placement::Tooltip) {
    setInputRegion({});
  }
  XMapWindow(connection.display(), m_window);
  if (placement != Placement::Tooltip
      && placement != Placement::Submenu
      && (!connection.grabKeyboard(m_window) || !connection.grabPointer(m_window, placement == Placement::Menu))) {
    connection.releaseInput(m_window);
    return false;
  }
  setRunning(true);
  onConfigure(static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h));
  return true;
}

void ShellPopup::setInputRegion(const std::vector<InputRect>& rects) {
  if (m_window) {
    m_connection.x11Connection->setInputRegion(m_window, rects);
  }
}

bool ShellPopup::resize(std::uint32_t width, std::uint32_t height, bool /*commit*/) {
  if (!m_window || !width || !height) {
    return false;
  }
  auto& connection = *m_connection.x11Connection;
  const auto screen = connection.screenGeometry();
  m_x = std::max(0, std::min(m_x, screen.width - static_cast<int>(width)));
  m_y = std::max(0, std::min(m_y, screen.height - static_cast<int>(height)));
  XMoveResizeWindow(connection.display(), m_window, m_x, m_y, width, height);
  onConfigure(width, height);
  return true;
}

void ShellPopup::repositionAnchor() {
  auto& connection = *m_connection.x11Connection;
  if (auto pos = connection.pointerPosition(); m_window && pos) {
    for (const auto& output : connection.outputs()) {
      const auto& g = output.geometry;
      auto [x, y] = *pos;
      if (x >= g.x && x < g.x + g.width && y >= g.y && y < g.y + g.height) {
        const int w = static_cast<int>(width());
        const int h = static_cast<int>(height());
        m_x = std::clamp(x, g.x, g.x + std::max(0, g.width - w));
        m_y = std::max(g.y, y + 20 + h > g.y + g.height ? y - h - 20 : y + 20);
        XMoveWindow(connection.display(), m_window, m_x, m_y);
        return;
      }
    }
  }
}
