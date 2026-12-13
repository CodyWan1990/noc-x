#pragma once

#include "core/poll_source.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <xcb/xcb.h>

class ClipboardService;
enum class VirtualPasteShortcut : std::uint8_t;

namespace x11 {

  class Connection;

  class Clipboard final : public PollSource {
  public:
    Clipboard(ClipboardService& service, Connection& connection);
    ~Clipboard() override;
    bool paste(VirtualPasteShortcut shortcut);
    void dispatch(const std::vector<pollfd>&, std::size_t) override;
    int pollTimeoutMs() const override;

  protected:
    void doAddPollFds(std::vector<pollfd>& fds) override;

  private:
    using Payload = std::shared_ptr<const std::vector<std::uint8_t>>;
    struct Transfer {
      xcb_window_t window;
      xcb_atom_t property;
      xcb_atom_t target;
      Payload data;
      std::size_t offset = 0;
      std::chrono::steady_clock::time_point lastProgress = std::chrono::steady_clock::now();
    };

    xcb_atom_t atom(const std::string& name);
    xcb_window_t owner();
    xcb_window_t createWindow();
    void ownerChanged(xcb_window_t window);
    void receive();
    bool copy(const std::vector<std::string>& types, Payload data);
    void send(const xcb_selection_request_event_t& request);
    void advance(const xcb_property_notify_event_t& property);

    ClipboardService& m_service;
    Connection& m_connection;
    xcb_connection_t* m_xcb = nullptr;
    xcb_window_t m_window = 0, m_requestor = 0;
    xcb_atom_t m_clipboard = 0, m_targets = 0, m_incr = 0, m_target = 0;
    int m_selectionEvent = -1;
    bool m_incremental = false;
    xcb_generic_event_t* m_queued = nullptr;
    std::vector<xcb_atom_t> m_formats;
    Payload m_data;
    std::vector<Transfer> m_transfers;
  };

} // namespace x11
