#include "x11/x11_toplevel.h"

#include "core/files/resource_paths.h"
#include "display_connection.h"
#include "render/core/image_decoder.h"
#include "render/gl_shared_context.h"
#include "shell/display/layer_surface.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <algorithm>
#include <vector>

namespace x11 {
  namespace {

    std::vector<unsigned long> loadWindowIcon() {
      const auto image = loadImageFile(paths::assetPath("noc-x.png").string(), 128);
      if (!image) {
        return {};
      }
      std::vector<unsigned long> icon{
          static_cast<unsigned long>(image->width), static_cast<unsigned long>(image->height)
      };
      const auto& pixels = image->rgba;
      icon.reserve(2 + pixels.size() / 4);
      for (std::size_t i = 0; i + 3 < pixels.size(); i += 4) {
        icon.push_back(
            (static_cast<unsigned long>(pixels[i + 3]) << 24)
            | (static_cast<unsigned long>(pixels[i]) << 16)
            | (static_cast<unsigned long>(pixels[i + 1]) << 8)
            | pixels[i + 2]
        );
      }
      return icon;
    }

  } // namespace

  Toplevel::Toplevel(DisplayConnection& connection)
      : DisplaySurface(connection), m_x11(*connection.x11Connection), m_egl(*connection.x11Egl) {}

  Toplevel::~Toplevel() {
    destroySurface();
    m_x11.destroyWindow(m_window);
  }

  void Toplevel::setMinSize(std::uint32_t width, std::uint32_t height) {
    XSizeHints hints{};
    hints.flags = PMinSize;
    hints.min_width = static_cast<int>(width);
    hints.min_height = static_cast<int>(height);
    XSetWMNormalHints(m_x11.display(), m_window, &hints);
  }

  bool Toplevel::open(
      const ToplevelConfig& config, const Geometry& output, std::function<void(const PointerEvent&)> pointer,
      std::function<void(const KeyboardEvent&)> keyboard
  ) {
    EGLint visual = 0;
    if (!eglGetConfigAttrib(m_egl.display(), m_egl.config(), EGL_NATIVE_VISUAL_ID, &visual) || visual == 0) {
      return false;
    }
    auto* display = m_x11.display();
    const Atom protocols = XInternAtom(display, "WM_PROTOCOLS", False);
    const Atom deleteWindow = XInternAtom(display, "WM_DELETE_WINDOW", False);
    const int w = static_cast<int>(config.width);
    const int h = static_cast<int>(config.height);
    const Geometry rect{output.x + (output.width - w) / 2, output.y + (output.height - h) / 2, w, h};
    m_window = m_x11.createWindow(
        static_cast<unsigned long>(visual), rect, WindowRole::Toplevel, config.title,
        [this, protocols, deleteWindow, pointer = std::move(pointer),
         keyboard = std::move(keyboard)](const XEvent& event) {
          if (event.type == ClientMessage
              && event.xclient.message_type == protocols
              && event.xclient.format == 32
              && static_cast<Atom>(event.xclient.data.l[0]) == deleteWindow) {
            setRunning(false);
            if (const auto callback = m_closedCallback) {
              callback();
            }
          } else if (event.type == ConfigureNotify) {
            const auto newWidth = static_cast<std::uint32_t>(event.xconfigure.width);
            const auto newHeight = static_cast<std::uint32_t>(event.xconfigure.height);
            if (newWidth != width() || newHeight != height()) {
              onConfigure(newWidth, newHeight);
            }
          } else if (event.type == Expose && event.xexpose.count == 0) {
            requestRedraw();
          } else {
            dispatchInput(event, pointer, keyboard);
          }
        }
    );
    static const auto icon = loadWindowIcon();
    if (!icon.empty()) {
      XChangeProperty(
          display, m_window, XInternAtom(display, "_NET_WM_ICON", False), XA_CARDINAL, 32, PropModeReplace,
          reinterpret_cast<const unsigned char*>(icon.data()), static_cast<int>(icon.size())
      );
    }
    setMinSize(config.minWidth, config.minHeight);
    attachX11Window(m_window);
    XMapWindow(display, m_window);
    setRunning(true);
    onConfigure(config.width, config.height);
    return true;
  }

  ContextMenuSurfaceFactory Toplevel::menuFactory() {
    return [this](
               auto width, auto height, auto rect, auto anchor, auto pointer, auto keyboard
           ) -> std::unique_ptr<Surface> {
      int x, y;
      Window child;
      if (!XTranslateCoordinates(m_x11.display(), m_window, m_x11.root(), anchor.x, anchor.y, &x, &y, &child)) {
        return nullptr;
      }
      return createMenu(
          m_connection, m_x11, m_egl, width, height, rect, std::move(pointer), std::move(keyboard), x, y, anchor.height
      );
    };
  }

  std::unique_ptr<Surface> createMenu(
      DisplayConnection& displayConnection, Connection& connection, GlSharedContext& egl, std::uint32_t width,
      std::uint32_t height, InputRect inputRect, std::function<void(const PointerEvent&, bool)> pointer,
      std::function<void(const KeyboardEvent&)> keyboard, int x, int y, int anchorHeight
  ) {
    const auto& outputs = connection.outputs();
    const auto output = std::ranges::find_if(outputs, [x, y](const x11::Output& item) {
      const auto& g = item.geometry;
      return x >= g.x && y >= g.y && x - g.x < g.width && y - g.y < g.height;
    });
    if (output == outputs.end()) {
      return nullptr;
    }
    const auto& g = output->geometry;
    const int maxY = std::max(0, g.height - static_cast<int>(height));
    const int below = y - g.y + anchorHeight;
    const int above = y - g.y - static_cast<int>(height);
    const int menuY = anchorHeight > 0 && below > maxY && above >= 0 ? above : below;
    auto menu = std::make_unique<LayerSurface>(
        displayConnection,
        LayerSurfaceConfig{
            .nameSpace = "noctalia-menu",
            .anchor = SurfaceAnchor::Top | SurfaceAnchor::Left,
            .width = width,
            .height = height,
            .marginTop = std::clamp(menuY, 0, maxY),
            .marginLeft = std::clamp(x - g.x, 0, std::max(0, g.width - static_cast<int>(width))),
        }
    );
    auto* surface = menu.get();
    if (!menu->initializeX11(
            connection, egl, *output,
            [surface, pointer = std::move(pointer)](const PointerEvent& event) {
              pointer(event, surface->x11ContainsInputPoint(event.sx, event.sy));
            },
            x11::WindowRole::Popup
        )) {
      return nullptr;
    }
    menu->setInputRegion({inputRect});
    menu->grabX11Input(true, std::move(keyboard), false);
    return menu;
  }

} // namespace x11
