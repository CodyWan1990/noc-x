#include "x11/x11_clipboard.h"

#include "core/log.h"
#include "shell/display/clipboard_service.h"
#include "shell/display/virtual_keyboard_service.h"
#include "x11/x11_connection.h"

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <sodium.h>
#include <utility>
#include <xcb/xfixes.h>
#include <xcb/xtest.h>

namespace x11 {
  namespace {
    constexpr Logger kLog("x11-clipboard");
    constexpr std::size_t kChunk = 128 * 1024;
    constexpr std::size_t kLimit = 200 * 1024 * 1024;

    template <typename T> auto owned(T* reply) { return std::unique_ptr<T, decltype(&std::free)>(reply, &std::free); }
  } // namespace

  Clipboard::Clipboard(ClipboardService& service, Connection& connection)
      : m_service(service), m_connection(connection), m_xcb(connection.xcb()) {
    if (xcb_connection_has_error(m_xcb)) {
      kLog.warn("cannot connect to X11 clipboard");
      return;
    }
    m_clipboard = atom("CLIPBOARD");
    m_targets = atom("TARGETS");
    m_incr = atom("INCR");
    m_window = createWindow();
    const auto* ext = xcb_get_extension_data(m_xcb, &xcb_xfixes_id);
    if (ext && ext->present) {
      auto version = owned(xcb_xfixes_query_version_reply(m_xcb, xcb_xfixes_query_version(m_xcb, 5, 0), nullptr));
      if (version && version->major_version >= 1) {
        m_selectionEvent = ext->first_event + XCB_XFIXES_SELECTION_NOTIFY;
        for (const auto selection : {m_clipboard, m_connection.shadowSelection()}) {
          xcb_xfixes_select_selection_input(
              m_xcb, m_window, selection,
              XCB_XFIXES_SELECTION_EVENT_MASK_SET_SELECTION_OWNER
                  | XCB_XFIXES_SELECTION_EVENT_MASK_SELECTION_WINDOW_DESTROY
                  | XCB_XFIXES_SELECTION_EVENT_MASK_SELECTION_CLIENT_CLOSE
          );
        }
      }
    }
    if (m_selectionEvent < 0) {
      kLog.warn("XFixes unavailable, cannot track clipboard changes");
    }
    m_service.m_nativeCopy = [this](const auto& types, Payload data) { return copy(types, std::move(data)); };
    ownerChanged(owner());
  }

  Clipboard::~Clipboard() {
    std::free(m_queued);
    m_service.m_nativeCopy = {};
  }

  xcb_atom_t Clipboard::atom(const std::string& name) {
    const auto cookie = xcb_intern_atom(m_xcb, false, static_cast<std::uint16_t>(name.size()), name.data());
    auto reply = owned(xcb_intern_atom_reply(m_xcb, cookie, nullptr));
    return reply ? reply->atom : 0;
  }

  xcb_window_t Clipboard::createWindow() {
    const auto id = xcb_generate_id(m_xcb);
    const std::uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_create_window(
        m_xcb, 0, id, static_cast<xcb_window_t>(m_connection.root()), 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY, 0,
        XCB_CW_EVENT_MASK, &mask
    );
    return id;
  }

  xcb_window_t Clipboard::owner() {
    auto reply = owned(xcb_get_selection_owner_reply(m_xcb, xcb_get_selection_owner(m_xcb, m_clipboard), nullptr));
    return reply ? reply->owner : 0;
  }

  void Clipboard::ownerChanged(xcb_window_t window) {
    if (window == m_window) {
      return;
    }
    m_data.reset();
    if (m_requestor) {
      xcb_destroy_window(m_xcb, m_requestor);
      m_requestor = 0;
    }
    m_service.handleSelection(nullptr);
    m_incremental = false;
    if (window) {
      m_service.m_pendingOrphanAdopt = false;
      m_service.m_selectionBackup.reset();
      m_requestor = createWindow();
      m_target = m_targets;
      xcb_convert_selection(m_xcb, m_requestor, m_clipboard, m_target, m_clipboard, XCB_CURRENT_TIME);
    }
  }

  void Clipboard::receive() {
    auto& read = m_service.m_activeRead;
    const auto limit = m_service.m_keepFromClosedApps ? kLimit : ClipboardService::maxEntryBytesFor(read.mimeType);
    const auto words = m_target == m_targets ? 1024U : static_cast<std::uint32_t>(limit / 4);
    const auto cookie = xcb_get_property(m_xcb, true, m_requestor, m_clipboard, XCB_ATOM_ANY, 0, words);
    auto reply = owned(xcb_get_property_reply(m_xcb, cookie, nullptr));
    if (!reply || reply->bytes_after || !reply->type) {
      m_incremental = false;
      m_service.cancelActiveRead();
      return;
    }
    if (m_target == m_targets) {
      if (reply->format != 32 || reply->type != XCB_ATOM_ATOM) {
        return;
      }
      ClipboardService::OfferState offer;
      const auto* atoms = static_cast<xcb_atom_t*>(xcb_get_property_value(reply.get()));
      std::vector<xcb_get_atom_name_cookie_t> names;
      names.reserve(reply->value_len);
      for (std::uint32_t i = 0; i < reply->value_len; ++i) {
        names.push_back(xcb_get_atom_name(m_xcb, atoms[i]));
      }
      for (const auto name : names) {
        auto value = owned(xcb_get_atom_name_reply(m_xcb, name, nullptr));
        if (value && value->name_len <= 256) {
          offer.mimeTypes.emplace_back(xcb_get_atom_name_name(value.get()), value->name_len);
        }
      }
      if (m_service.beginSelectionRead(offer)) {
        m_target = atom(m_service.m_activeRead.mimeType);
        xcb_convert_selection(m_xcb, m_requestor, m_clipboard, m_target, m_clipboard, XCB_CURRENT_TIME);
      }
      return;
    }
    if (!m_incremental && reply->type == m_incr && reply->format == 32) {
      m_incremental = true;
      return;
    }
    if (read.mimeType.empty()
        || reply->format != 8
        || read.buffer.size() > limit
        || reply->value_len > limit - read.buffer.size()) {
      m_incremental = false;
      m_service.cancelActiveRead();
      return;
    }
    auto* bytes = static_cast<std::uint8_t*>(xcb_get_property_value(reply.get()));
    read.buffer.insert(read.buffer.end(), bytes, bytes + reply->value_len);
    if (read.sensitive) {
      sodium_memzero(bytes, reply->value_len);
    }
    if (!m_incremental || !reply->value_len) {
      m_target = 0;
      m_incremental = false;
      m_service.finishRead(false);
    }
  }

  bool Clipboard::copy(const std::vector<std::string>& types, Payload data) {
    if (data->size() > kLimit) {
      return false;
    }
    xcb_set_selection_owner(m_xcb, m_window, m_clipboard, XCB_CURRENT_TIME);
    if (owner() != m_window) {
      return false;
    }
    if (m_requestor) {
      xcb_destroy_window(m_xcb, m_requestor);
      m_requestor = 0;
    }
    m_incremental = false;
    m_service.cancelActiveRead();
    m_service.m_pendingOrphanAdopt = false;
    m_service.m_selectionBackup.reset();
    m_service.setSelectionText(std::nullopt);
    m_data = std::move(data);
    m_formats = {m_targets};
    for (const auto& type : types) {
      m_formats.push_back(atom(type));
    }
    if (ClipboardService::isTextMimeType(types.front())) {
      m_formats.push_back(atom("UTF8_STRING"));
    }
    if (m_service.beginSelectionRead({.mimeTypes = types})) {
      m_service.m_activeRead.buffer = *m_data;
      m_service.finishRead(false);
    }
    return true;
  }

  void Clipboard::send(const xcb_selection_request_event_t& req) {
    if (req.owner != m_window || req.requestor == m_window || req.requestor == m_requestor) {
      return;
    }
    const auto prop = req.property ? req.property : req.target;
    xcb_selection_notify_event_t reply{};
    reply.response_type = XCB_SELECTION_NOTIFY;
    reply.requestor = req.requestor;
    reply.selection = req.selection;
    reply.time = req.time;
    reply.target = req.target;
    if (m_data && req.selection == m_clipboard && std::ranges::contains(m_formats, req.target)) {
      reply.property = prop;
      if (req.target == m_targets) {
        xcb_change_property(
            m_xcb, XCB_PROP_MODE_REPLACE, req.requestor, prop, XCB_ATOM_ATOM, 32,
            static_cast<std::uint32_t>(m_formats.size()), m_formats.data()
        );
      } else if (m_data->size() <= kChunk) {
        xcb_change_property(
            m_xcb, XCB_PROP_MODE_REPLACE, req.requestor, prop, req.target, 8,
            static_cast<std::uint32_t>(m_data->size()), m_data->data()
        );
      } else if (m_transfers.size() < 16) {
        const std::uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
        xcb_change_window_attributes(m_xcb, req.requestor, XCB_CW_EVENT_MASK, &mask);
        const auto size = static_cast<std::uint32_t>(m_data->size());
        m_transfers.push_back({req.requestor, prop, req.target, m_data});
        xcb_change_property(m_xcb, XCB_PROP_MODE_REPLACE, req.requestor, prop, m_incr, 32, 1, &size);
      } else {
        reply.property = XCB_ATOM_NONE;
      }
    }
    char wire[32]{};
    std::memcpy(wire, &reply, sizeof(reply));
    xcb_send_event(m_xcb, false, req.requestor, 0, wire);
  }

  void Clipboard::advance(const xcb_property_notify_event_t& property) {
    if (property.state == XCB_PROPERTY_NEW_VALUE) {
      if (m_incremental && property.window == m_requestor && property.atom == m_clipboard) {
        receive();
      }
      return;
    }
    for (auto it = m_transfers.begin(); it != m_transfers.end(); ++it) {
      if (it->window == property.window && it->property == property.atom) {
        const auto size = std::min(kChunk, it->data->size() - it->offset);
        xcb_change_property(
            m_xcb, XCB_PROP_MODE_REPLACE, it->window, it->property, it->target, 8, static_cast<std::uint32_t>(size),
            it->data->data() + it->offset
        );
        it->offset += size;
        it->lastProgress = std::chrono::steady_clock::now();
        if (!size) {
          m_transfers.erase(it);
        }
        return;
      }
    }
  }

  int Clipboard::pollTimeoutMs() const {
    if (m_queued) {
      return 0;
    }
    return m_transfers.empty() ? -1 : 5000;
  }

  void Clipboard::doAddPollFds(std::vector<pollfd>& fds) {
    if (!xcb_connection_has_error(m_xcb)) {
      xcb_flush(m_xcb);
      if (!m_queued) {
        m_queued = xcb_poll_for_queued_event(m_xcb);
      }
      fds.push_back({.fd = xcb_get_file_descriptor(m_xcb), .events = POLLIN});
    }
  }

  void Clipboard::dispatch(const std::vector<pollfd>&, std::size_t) {
    while (auto event = owned(m_queued ? std::exchange(m_queued, nullptr) : xcb_poll_for_event(m_xcb))) {
      const auto type = event->response_type & 0x7f;
      if ((event->response_type & 0x80) && type != XCB_SELECTION_NOTIFY) {
        continue;
      }
      if (type == m_selectionEvent) {
        const auto& change = *reinterpret_cast<xcb_xfixes_selection_notify_event_t*>(event.get());
        if (change.selection == m_clipboard && change.owner == owner()) {
          ownerChanged(change.owner);
        } else if (change.selection != m_clipboard) {
          m_connection.selectionChanged(change.selection);
        }
      } else if (type == XCB_SELECTION_NOTIFY) {
        const auto& notify = *reinterpret_cast<xcb_selection_notify_event_t*>(event.get());
        if (m_requestor
            && notify.requestor == m_requestor
            && notify.selection == m_clipboard
            && notify.property == m_clipboard
            && notify.target == m_target
            && m_target) {
          receive();
        }
      } else if (type == XCB_SELECTION_REQUEST) {
        send(*reinterpret_cast<xcb_selection_request_event_t*>(event.get()));
      } else if (type == XCB_PROPERTY_NOTIFY) {
        advance(*reinterpret_cast<xcb_property_notify_event_t*>(event.get()));
      } else if (type == XCB_DESTROY_NOTIFY) {
        const auto window = reinterpret_cast<xcb_destroy_notify_event_t*>(event.get())->window;
        std::erase_if(m_transfers, [window](const auto& item) { return item.window == window; });
      }
    }
    const auto cutoff = std::chrono::steady_clock::now() - std::chrono::seconds(30);
    std::erase_if(m_transfers, [cutoff](const auto& item) { return item.lastProgress < cutoff; });
  }

  bool Clipboard::paste(VirtualPasteShortcut shortcut) {
    const auto* ext = xcb_get_extension_data(m_xcb, &xcb_test_id);
    if (!ext || !ext->present) {
      return false;
    }
    auto* display = m_connection.display();
    const auto ctrl = XKeysymToKeycode(display, XK_Control_L);
    const auto shift = XKeysymToKeycode(display, XK_Shift_L);
    const auto key = XKeysymToKeycode(display, shortcut == VirtualPasteShortcut::ShiftInsert ? XK_Insert : XK_v);
    if (!ctrl || !shift || !key) {
      return false;
    }
    const auto sendKey = [this](std::uint8_t code, bool pressed) {
      xcb_test_fake_input(m_xcb, pressed ? XCB_KEY_PRESS : XCB_KEY_RELEASE, code, 0, 0, 0, 0, 0);
    };
    XSync(display, False);
    if (shortcut != VirtualPasteShortcut::ShiftInsert) {
      sendKey(ctrl, true);
    }
    if (shortcut != VirtualPasteShortcut::CtrlV) {
      sendKey(shift, true);
    }
    sendKey(key, true);
    sendKey(key, false);
    if (shortcut != VirtualPasteShortcut::CtrlV) {
      sendKey(shift, false);
    }
    if (shortcut != VirtualPasteShortcut::ShiftInsert) {
      sendKey(ctrl, false);
    }
    return xcb_flush(m_xcb) > 0;
  }

} // namespace x11
