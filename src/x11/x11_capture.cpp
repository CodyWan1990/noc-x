#include "x11/x11_capture.h"

#include "capture/pointer_cursor_capture.h"
#include "capture/toplevel_thumbnail_capture.h"
#include "core/display_types.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <algorithm>
#include <bit>
#include <cstdlib>
#include <memory>
#include <xcb/xfixes.h>

namespace x11 {
  namespace {
    template <typename T> auto owned(T* reply) { return std::unique_ptr<T, decltype(&std::free)>(reply, &std::free); }

    std::uint8_t channel(unsigned long pixel, unsigned long mask) {
      if (!mask) {
        return 0;
      }
      const auto shift = std::countr_zero(mask);
      return static_cast<std::uint8_t>(((pixel & mask) >> shift) * 255 / (mask >> shift));
    }
  } // namespace

  std::uint32_t focusedWindow(Connection& connection) {
    auto* c = connection.xcb();
    const auto root = static_cast<xcb_window_t>(connection.root());
    const auto active = static_cast<xcb_atom_t>(XInternAtom(connection.display(), "_NET_ACTIVE_WINDOW", False));
    auto property =
        owned(xcb_get_property_reply(c, xcb_get_property(c, false, root, active, XCB_ATOM_WINDOW, 0, 1), nullptr));
    if (property && property->format == 32 && property->value_len == 1) {
      const auto window = *static_cast<xcb_window_t*>(xcb_get_property_value(property.get()));
      if (window > 1 && window != root) {
        return window;
      }
    }
    auto focus = owned(xcb_get_input_focus_reply(c, xcb_get_input_focus(c), nullptr));
    return focus && focus->focus > 1 && focus->focus != root ? focus->focus : 0;
  }

  std::optional<Geometry> windowGeometry(Connection& connection, std::uint32_t window) {
    auto* c = connection.xcb();
    const auto root = static_cast<xcb_window_t>(connection.root());
    auto attrs = owned(xcb_get_window_attributes_reply(c, xcb_get_window_attributes(c, window), nullptr));
    if (!attrs || attrs->map_state != XCB_MAP_STATE_VIEWABLE) {
      return std::nullopt;
    }
    auto geom = owned(xcb_get_geometry_reply(c, xcb_get_geometry(c, window), nullptr));
    auto pos = owned(xcb_translate_coordinates_reply(c, xcb_translate_coordinates(c, window, root, 0, 0), nullptr));
    if (!geom || !pos || !pos->same_screen) {
      return std::nullopt;
    }
    return Geometry{pos->dst_x, pos->dst_y, geom->width, geom->height};
  }

  std::optional<ScreencopyImage> thumbnail(Connection& connection, std::uint32_t window, int width, int height) {
    if (!window) {
      return std::nullopt;
    }
    auto* c = connection.xcb();
    auto geom = owned(xcb_get_geometry_reply(c, xcb_get_geometry(c, window), nullptr));
    if (!geom
        || (geom->depth != 24 && geom->depth != 32)
        || static_cast<std::uint64_t>(geom->width) * geom->height > 32000000
        || xcb_get_setup(c)->image_byte_order != XCB_IMAGE_ORDER_LSB_FIRST) {
      return std::nullopt;
    }
    auto image = owned(xcb_get_image_reply(
        c, xcb_get_image(c, XCB_IMAGE_FORMAT_Z_PIXMAP, window, 0, 0, geom->width, geom->height, ~0U), nullptr
    ));
    if (!image || image->length != static_cast<std::uint32_t>(geom->width) * geom->height) {
      return std::nullopt;
    }
    return capture::makeToplevelThumbnail(
        {xcb_get_image_data(image.get()), static_cast<std::size_t>(image->length) * 4}, geom->width, geom->height,
        geom->depth == 32 ? PixelFormat::ARGB8888 : PixelFormat::XRGB8888, width, height, OutputTransform::Normal
    );
  }

  std::optional<capture::ScreenshotImage>
  captureScreen(Connection& connection, Geometry rect, bool cursor, bool retain) {
    const auto screen = connection.screenGeometry();
    const int left = std::max(0, rect.x);
    const int top = std::max(0, rect.y);
    const int width = std::min(screen.width, rect.x + rect.width) - left;
    const int height = std::min(screen.height, rect.y + rect.height) - top;
    if (width <= 0 || height <= 0 || static_cast<std::int64_t>(width) * height > 100000000) {
      return std::nullopt;
    }
    auto destroy = [](XImage* image) { XDestroyImage(image); };
    std::unique_ptr<XImage, decltype(destroy)> source(
        XGetImage(
            connection.display(), connection.root(), left, top, static_cast<unsigned>(width),
            static_cast<unsigned>(height), AllPlanes, ZPixmap
        ),
        destroy
    );
    if (!source) {
      return std::nullopt;
    }
    capture::ScreenshotImage result{.image = {.width = width, .height = height}};
    auto& pixels = result.image.rgba;
    pixels.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    auto* dst = pixels.data();
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const auto pixel = XGetPixel(source.get(), x, y);
        *dst++ = channel(pixel, source->red_mask);
        *dst++ = channel(pixel, source->green_mask);
        *dst++ = channel(pixel, source->blue_mask);
        *dst++ = 255;
      }
    }
    if (!cursor && !retain) {
      return result;
    }
    auto* c = connection.xcb();
    const auto* ext = xcb_get_extension_data(c, &xcb_xfixes_id);
    if (!ext || !ext->present) {
      return result;
    }
    auto reply = owned(xcb_xfixes_get_cursor_image_reply(c, xcb_xfixes_get_cursor_image(c), nullptr));
    if (!reply || reply->length != static_cast<std::uint32_t>(reply->width) * reply->height) {
      result.cursorStatus = capture::CursorToggleStatus::CaptureFailed;
      return result;
    }
    capture::CapturedCursor captured{
        .visible = true,
        .image = {.width = reply->width, .height = reply->height},
        .x = reply->x - left,
        .y = reply->y - top,
        .hotspotX = reply->xhot,
        .hotspotY = reply->yhot,
    };
    const auto* argb = xcb_xfixes_get_cursor_image_cursor_image(reply.get());
    for (std::uint32_t i = 0; i < reply->length; ++i) {
      const auto alpha = argb[i] >> 24;
      for (int shift : {16, 8, 0}) {
        const auto value = (argb[i] >> shift) & 255U;
        captured.image.rgba.push_back(static_cast<std::uint8_t>(alpha ? std::min(255U, value * 255U / alpha) : 0));
      }
      captured.image.rgba.push_back(static_cast<std::uint8_t>(alpha));
    }
    result = capture::composeCapturedCursor(std::move(result.image), std::move(captured));
    if (cursor && result.alternative) {
      std::swap(result.image, *result.alternative);
      result.cursorVisible = true;
    }
    if (!retain) {
      result.alternative.reset();
    }
    return result;
  }

} // namespace x11
