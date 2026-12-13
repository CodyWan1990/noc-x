#include "compositors/bspwm/bspwm_workspace_backend.h"

#include "compositors/unix_socket.h"
#include "shell/display/toplevel_info.h"
#include "system/process.h"
#include "x11/x11_connection.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <format>
#include <iterator>
#include <memory>
#include <nlohmann/json.hpp>
#include <span>
#include <sys/socket.h>
#include <tuple>
#include <unistd.h>
#include <utility>
#include <xcb/xcb.h>

namespace {

  using Json = nlohmann::json;
  using Clock = std::chrono::steady_clock;
  using namespace std::chrono_literals;

  constexpr std::size_t kMaxSnapshotSize = 8 * 1024 * 1024;
  constexpr auto kRefreshInterval = 1s;
  constexpr auto kMinRefreshInterval = 30ms;

  const Json& field(const Json& object, std::string_view key) {
    static const Json missing;
    const auto it = object.find(key);
    return it == object.end() ? missing : *it;
  }

  std::string stringField(const Json& object, std::string_view key) {
    const auto& value = field(object, key);
    return value.is_string() ? value.get<std::string>() : std::string{};
  }

  std::uint32_t idField(const Json& object, std::string_view key) {
    const auto& value = field(object, key);
    if (!value.is_number_unsigned() || value.get<std::uint64_t>() > UINT32_MAX) {
      return 0;
    }
    return value.get<std::uint32_t>();
  }

  int coordinate(const Json& rectangle, std::string_view key) {
    const auto& value = field(rectangle, key);
    if (!value.is_number_integer()) {
      return 0;
    }
    const auto number = value.get<std::int64_t>();
    return number >= INT16_MIN && number <= INT16_MAX ? static_cast<int>(number) : 0;
  }

  std::string selector(std::uint32_t id) { return std::format("0x{:08x}", id); }

  void collectWindows(
      const Json& root, const std::string& outputName, Workspace& workspace, std::vector<WorkspaceWindow>& windows,
      bool& hasFullscreen
  ) {
    std::vector<const Json*> pending{&root};
    while (!pending.empty()) {
      const auto& node = *pending.back();
      pending.pop_back();
      if (!node.is_object()) {
        continue;
      }
      const auto& client = field(node, "client");
      if (const auto id = idField(node, "id"); client.is_object() && id != 0) {
        const bool hidden = field(node, "hidden") == true;
        const bool urgent = field(client, "urgent") == true;
        const auto& state = field(client, "state");
        const bool floating = state == "floating";
        hasFullscreen = hasFullscreen || (workspace.active && !hidden && state == "fullscreen");
        const auto& rectangle = field(client, floating ? "floatingRectangle" : "tiledRectangle");
        auto appId = stringField(client, "className");
        if (appId.empty()) {
          appId = stringField(client, "instanceName");
        }
        workspace.occupied = true;
        workspace.urgent = workspace.urgent || urgent;
        windows.push_back(
            WorkspaceWindow{
                .windowId = selector(id),
                .workspaceKey = workspace.id,
                .appId = std::move(appId),
                .title = {},
                .x = coordinate(rectangle, "x"),
                .y = coordinate(rectangle, "y"),
                .outputName = outputName,
                .minimizeState = WindowMinimizeState{.minimized = hidden, .minimizable = true},
            }
        );
      }
      pending.push_back(&field(node, "secondChild"));
      pending.push_back(&field(node, "firstChild"));
    }
  }

  bool bspc(const std::vector<std::string>& args) {
    return process::runSyncWithTimeoutAndOutputLimit(args, compositors::kIpcRequestTimeout, 4096);
  }

  std::optional<int> monitorPadding(const std::string& monitor, const std::string& setting) {
    const auto result = process::runSyncWithTimeoutAndOutputLimit(
        {"bspc", "config", "-m", monitor, setting}, compositors::kIpcRequestTimeout, 64
    );
    int padding = 0;
    if (!result
        || std::from_chars(result.out.data(), result.out.data() + result.out.size(), padding).ec != std::errc{}) {
      return std::nullopt;
    }
    return padding;
  }

  xcb_atom_t internAtom(xcb_connection_t* connection, std::string_view name) {
    const auto cookie = xcb_intern_atom(connection, 0, static_cast<std::uint16_t>(name.size()), name.data());
    const std::unique_ptr<xcb_intern_atom_reply_t, decltype(&std::free)> reply(
        xcb_intern_atom_reply(connection, cookie, nullptr), &std::free
    );
    return reply ? reply->atom : xcb_atom_t{0};
  }

  std::string readTitle(xcb_connection_t* connection, xcb_get_property_cookie_t cookie) {
    const std::unique_ptr<xcb_get_property_reply_t, decltype(&std::free)> reply(
        xcb_get_property_reply(connection, cookie, nullptr), &std::free
    );
    if (!reply || reply->format != 8) {
      return {};
    }
    const auto* data = static_cast<const char*>(xcb_get_property_value(reply.get()));
    const auto size = static_cast<std::size_t>(xcb_get_property_value_length(reply.get()));
    std::string title;
    title.reserve(size);
    for (std::size_t i = 0; i < size && data[i] != '\0'; ++i) {
      const auto byte = static_cast<unsigned char>(data[i]);
      if (reply->type == XCB_ATOM_STRING && byte >= 0x80) {
        title.push_back(static_cast<char>(0xc0 | (byte >> 6)));
        title.push_back(static_cast<char>(0x80 | (byte & 0x3f)));
      } else {
        title.push_back(data[i]);
      }
    }
    return title;
  }

  std::shared_ptr<ToplevelIconPixels> readIcon(xcb_connection_t* connection, xcb_get_property_cookie_t cookie) {
    const std::unique_ptr<xcb_get_property_reply_t, decltype(&std::free)> reply(
        xcb_get_property_reply(connection, cookie, nullptr), &std::free
    );
    if (!reply || reply->type != XCB_ATOM_CARDINAL || reply->format != 32) {
      return {};
    }
    const auto* data = static_cast<const std::uint32_t*>(xcb_get_property_value(reply.get()));
    const auto bytes = static_cast<std::size_t>(xcb_get_property_value_length(reply.get()));
    std::span<const std::uint32_t> remaining(data, bytes / sizeof(*data));
    std::span<const std::uint32_t> selected;
    int bestDistance = 257;
    int width = 0;
    int height = 0;
    while (remaining.size() >= 2) {
      const auto w = remaining[0];
      const auto h = remaining[1];
      remaining = remaining.subspan(2);
      if (w == 0 || h == 0 || w > remaining.size() / h) {
        break;
      }
      const auto pixels = static_cast<std::size_t>(w) * h;
      if (w <= 256 && h <= 256) {
        const auto distance = std::abs(static_cast<int>(std::max(w, h)) - 48);
        if (distance < bestDistance) {
          bestDistance = distance;
          width = static_cast<int>(w);
          height = static_cast<int>(h);
          selected = remaining.first(pixels);
        }
      }
      remaining = remaining.subspan(pixels);
    }
    if (selected.empty()) {
      return {};
    }
    auto icon = std::make_shared<ToplevelIconPixels>();
    icon->width = width;
    icon->height = height;
    icon->rgba.reserve(selected.size() * 4);
    for (const auto argb : selected) {
      icon->rgba.push_back(static_cast<std::uint8_t>(argb >> 16));
      icon->rgba.push_back(static_cast<std::uint8_t>(argb >> 8));
      icon->rgba.push_back(static_cast<std::uint8_t>(argb));
      icon->rgba.push_back(static_cast<std::uint8_t>(argb >> 24));
    }
    return icon;
  }

} // namespace

std::string BspwmWorkspaceBackend::socketPath() {
  if (const auto* socket = std::getenv("BSPWM_SOCKET")) {
    return socket;
  }
  char* hostname = nullptr;
  int display = 0;
  int screen = 0;
  const bool parsed = xcb_parse_display(nullptr, &hostname, &display, &screen) != 0;
  const std::unique_ptr<char, decltype(&std::free)> host(hostname, &std::free);
  return parsed ? std::format("/tmp/bspwm{}_{}_{}-socket", host ? host.get() : "", display, screen) : std::string{};
}

BspwmWorkspaceBackend::~BspwmWorkspaceBackend() { cleanup(); }

void BspwmWorkspaceBackend::initialize() {
  m_xcb = xcb_connect(nullptr, nullptr);
  if (xcb_connection_has_error(m_xcb) != 0) {
    xcb_disconnect(m_xcb);
    m_xcb = nullptr;
  } else {
    m_windowNameAtom = internAtom(m_xcb, "_NET_WM_NAME");
    m_utf8Atom = internAtom(m_xcb, "UTF8_STRING");
    m_iconAtom = internAtom(m_xcb, "_NET_WM_ICON");
  }
  refresh();
}

bool BspwmWorkspaceBackend::connectSocket() {
  const int fd = compositors::connectUnixSocket(socketPath(), SOCK_NONBLOCK);
  if (fd < 0) {
    return false;
  }
  using namespace std::string_view_literals;
  if (!compositors::sendAll(fd, "subscribe\0all\0"sv)) {
    ::close(fd);
    return false;
  }
  m_eventFd = fd;
  return true;
}

void BspwmWorkspaceBackend::refresh() {
  m_lastRefresh = Clock::now();
  m_nextRefresh = m_lastRefresh + kRefreshInterval;
  const auto previousWindows = m_windows;
  const auto previousFocus = focusedWindowId();
  const bool reconnecting = m_eventFd < 0;
  if (reconnecting) {
    m_icons.clear();
  }
  bool updated = false;
  if (m_eventFd >= 0 || connectSocket()) {
    const auto snapshot = process::runSyncWithTimeoutAndOutputLimit(
        {"bspc", "wm", "-d"}, compositors::kIpcRequestTimeout, kMaxSnapshotSize
    );
    updated = snapshot && !snapshot.outTruncated && parseState(snapshot.out);
    if (updated) {
      fillWindowMetadata();
    }
  }
  if (!updated) {
    if (!reconnecting) {
      return;
    }
    m_monitors.clear();
    m_windows.clear();
    m_focusedMonitor = 0;
    m_hasFullscreen = false;
  }
  if (m_changeCallback) {
    m_changeCallback();
  }
  const auto windowFields = [](const auto& window) {
    return std::tie(
        window.windowId, window.workspaceKey, window.appId, window.title, window.outputName, window.minimizeState,
        window.x, window.y
    );
  };
  if (m_windowChangeCallback
      && (previousFocus != focusedWindowId()
          || !std::ranges::equal(previousWindows, m_windows, std::ranges::equal_to{}, windowFields, windowFields))) {
    m_windowChangeCallback();
  }
}

bool BspwmWorkspaceBackend::parseState(std::string_view payload) {
  const auto state = Json::parse(payload, nullptr, false);
  const auto& monitorList = field(state, "monitors");
  if (!monitorList.is_array()) {
    return false;
  }
  std::vector<Monitor> monitors;
  std::vector<WorkspaceWindow> windows;
  bool hasFullscreen = false;
  for (const auto& monitorValue : monitorList) {
    const auto& rectangle = field(monitorValue, "rectangle");
    Monitor monitor{
        .id = idField(monitorValue, "id"),
        .name = stringField(monitorValue, "name"),
        .geometry =
            {
                coordinate(rectangle, "x"),
                coordinate(rectangle, "y"),
                static_cast<std::int32_t>(std::min(idField(rectangle, "width"), std::uint32_t{UINT16_MAX})),
                static_cast<std::int32_t>(std::min(idField(rectangle, "height"), std::uint32_t{UINT16_MAX})),
            },
        .workspaces = {},
    };
    const auto& desktops = field(monitorValue, "desktops");
    if (monitor.id == 0 || monitor.name.empty() || !desktops.is_array()) {
      return false;
    }
    const auto focusedDesktop = idField(monitorValue, "focusedDesktopId");
    for (const auto& desktop : desktops) {
      const auto id = idField(desktop, "id");
      if (id == 0) {
        return false;
      }
      Workspace workspace{
          .id = selector(id),
          .name = stringField(desktop, "name"),
          .coordinates = {},
          .index = static_cast<std::uint32_t>(monitor.workspaces.size() + 1),
          .active = id == focusedDesktop,
      };
      if (workspace.active) {
        monitor.focusedWindow = idField(desktop, "focusedNodeId");
      }
      collectWindows(field(desktop, "root"), monitor.name, workspace, windows, hasFullscreen);
      monitor.workspaces.push_back(std::move(workspace));
    }
    monitors.push_back(std::move(monitor));
  }
  m_focusedMonitor = idField(state, "focusedMonitorId");
  m_hasFullscreen = hasFullscreen;
  m_monitors = std::move(monitors);
  m_windows = std::move(windows);
  return true;
}

void BspwmWorkspaceBackend::fillWindowMetadata() {
  if (m_xcb == nullptr || xcb_connection_has_error(m_xcb) != 0) {
    return;
  }
  struct Requests {
    xcb_get_property_cookie_t title;
    xcb_get_property_cookie_t legacyTitle;
    std::optional<xcb_get_property_cookie_t> icon;
  };
  std::vector<Requests> requests;
  // shortcut: refresh icons when windows appear, subscribe to X11 property changes for live icon updates.
  std::erase_if(m_icons, [this](const auto& entry) { return findWindow(entry.first) == nullptr; });
  requests.reserve(m_windows.size());
  for (const auto& window : m_windows) {
    const auto id = x11::windowIdFromSelector(window.windowId);
    const auto utf8 = xcb_get_property(m_xcb, 0, id, m_windowNameAtom, m_utf8Atom, 0, 1024);
    const auto legacy = xcb_get_property(m_xcb, 0, id, XCB_ATOM_WM_NAME, XCB_GET_PROPERTY_TYPE_ANY, 0, 1024);
    Requests windowRequests{.title = utf8, .legacyTitle = legacy, .icon = std::nullopt};
    if (!m_icons.contains(window.windowId)) {
      windowRequests.icon = xcb_get_property(m_xcb, 0, id, m_iconAtom, XCB_ATOM_CARDINAL, 0, 131072);
    }
    requests.push_back(windowRequests);
  }
  for (std::size_t i = 0; i < m_windows.size(); ++i) {
    const auto& [utf8, legacy, iconRequest] = requests[i];
    auto title = readTitle(m_xcb, utf8);
    auto legacyTitle = readTitle(m_xcb, legacy);
    m_windows[i].title = title.empty() ? std::move(legacyTitle) : std::move(title);
    if (iconRequest.has_value()) {
      auto icon = readIcon(m_xcb, *iconRequest);
      if (icon != nullptr) {
        icon->serial = ++m_iconSerial;
      }
      m_icons.emplace(m_windows[i].windowId, std::move(icon));
    }
  }
}

void BspwmWorkspaceBackend::setOutputNameResolver(Resolver resolver) { m_outputNameResolver = std::move(resolver); }

void BspwmWorkspaceBackend::setOutputGeometryResolver(OutputGeometryResolver resolver) {
  m_outputGeometryResolver = std::move(resolver);
}

void BspwmWorkspaceBackend::setChangeCallback(WorkspaceBackend::ChangeCallback callback) {
  m_changeCallback = std::move(callback);
}

void BspwmWorkspaceBackend::setWindowChangeCallback(WorkspaceBackend::ChangeCallback callback) {
  m_windowChangeCallback = std::move(callback);
}

std::string BspwmWorkspaceBackend::outputName(OutputHandle* output) const {
  return output != nullptr && m_outputNameResolver ? m_outputNameResolver(output) : std::string{};
}

const BspwmWorkspaceBackend::Monitor* BspwmWorkspaceBackend::monitorForName(std::string_view name) const {
  const auto found = std::ranges::find(m_monitors, name, &Monitor::name);
  if (found != m_monitors.end()) {
    return &*found;
  }
  if (m_outputGeometryResolver) {
    const auto geometry = m_outputGeometryResolver(name);
    if (geometry.has_value()) {
      const auto match = std::ranges::find(m_monitors, *geometry, &Monitor::geometry);
      if (match != m_monitors.end()
          && std::ranges::find(std::next(match), m_monitors.end(), *geometry, &Monitor::geometry) == m_monitors.end()) {
        return &*match;
      }
    }
  }
  return m_monitors.size() == 1 ? &m_monitors.front() : nullptr;
}

std::function<void()>
BspwmWorkspaceBackend::reserveDockSpace(std::string_view outputName, std::string_view edge, int depth) const {
  const auto* monitor = monitorForName(outputName);
  if (!monitor || depth <= 0) {
    return {};
  }
  const auto id = selector(monitor->id);
  const auto setting = std::format("{}_padding", edge);
  const auto previous = monitorPadding(id, setting);
  if (!previous || *previous >= depth) {
    return {};
  }
  const auto ignored = process::runSyncWithTimeoutAndOutputLimit(
      {"bspc", "config", "ignore_ewmh_struts"}, compositors::kIpcRequestTimeout, 64
  );
  if (!ignored
      || !ignored.out.starts_with("false")
      || !bspc({"bspc", "config", "-m", id, setting, std::to_string(depth)})) {
    return {};
  }
  // bspwm grows padding on map but never releases it when the strut disappears.
  return [id, setting, depth, before = *previous] {
    if (monitorPadding(id, setting) == depth) {
      bspc({"bspc", "config", "-m", id, setting, std::to_string(before)});
    }
  };
}

void BspwmWorkspaceBackend::activate(const std::string& id) { activateForOutput(nullptr, id); }

void BspwmWorkspaceBackend::activateForOutput(OutputHandle* output, const std::string& id) {
  activateOnOutput(outputName(output), id);
}

void BspwmWorkspaceBackend::activateOnOutput(const std::string& outputName, const std::string& id) {
  std::vector<Workspace> workspaces;
  apply(workspaces, outputName);
  auto selected = std::ranges::find(workspaces, id, &Workspace::id);
  if (selected == workspaces.end()) {
    selected = std::ranges::find(workspaces, id, &Workspace::name);
  }
  if (selected != workspaces.end()) {
    (void)bspc({"bspc", "desktop", "-f", selected->id});
  }
}

void BspwmWorkspaceBackend::activateForOutput(OutputHandle* output, const Workspace& workspace) {
  activateForOutput(output, workspace.id);
}

std::vector<Workspace> BspwmWorkspaceBackend::all() const {
  std::vector<Workspace> result;
  for (const auto& monitor : m_monitors) {
    result.insert(result.end(), monitor.workspaces.begin(), monitor.workspaces.end());
  }
  return result;
}

std::vector<Workspace> BspwmWorkspaceBackend::forOutput(OutputHandle* output) const {
  if (output == nullptr) {
    return all();
  }
  const auto* monitor = monitorForName(outputName(output));
  return monitor ? monitor->workspaces : std::vector<Workspace>{};
}

void BspwmWorkspaceBackend::apply(std::vector<Workspace>& workspaces, const std::string& outputName) const {
  if (outputName.empty()) {
    workspaces = all();
  } else if (const auto* monitor = monitorForName(outputName)) {
    workspaces = monitor->workspaces;
  } else {
    workspaces.clear();
  }
}

std::vector<std::string> BspwmWorkspaceBackend::workspaceKeys(const std::string& outputName) const {
  std::vector<Workspace> workspaces;
  apply(workspaces, outputName);
  std::vector<std::string> keys;
  keys.reserve(workspaces.size());
  for (const auto& workspace : workspaces) {
    keys.push_back(workspace.id);
  }
  return keys;
}

std::vector<WorkspaceWindow> BspwmWorkspaceBackend::workspaceWindows(OutputHandle* output) const {
  return workspaceWindows(outputName(output));
}

std::vector<WorkspaceWindow> BspwmWorkspaceBackend::workspaceWindows(const std::string& outputName) const {
  if (outputName.empty()) {
    return m_windows;
  }
  const auto* monitor = monitorForName(outputName);
  std::vector<WorkspaceWindow> windows;
  if (monitor != nullptr) {
    std::ranges::copy_if(m_windows, std::back_inserter(windows), [monitor](const auto& window) {
      return window.outputName == monitor->name;
    });
  }
  return windows;
}

std::unordered_map<std::string, std::vector<std::string>>
BspwmWorkspaceBackend::appIdsByWorkspace(OutputHandle* output) const {
  return appIdsByWorkspace(outputName(output));
}

std::unordered_map<std::string, std::vector<std::string>>
BspwmWorkspaceBackend::appIdsByWorkspace(const std::string& outputName) const {
  std::unordered_map<std::string, std::vector<std::string>> result;
  for (const auto& window : workspaceWindows(outputName)) {
    if (!window.appId.empty()) {
      auto& ids = result[window.workspaceKey];
      if (std::ranges::find(ids, window.appId) == ids.end()) {
        ids.push_back(window.appId);
      }
    }
  }
  return result;
}

std::optional<std::string> BspwmWorkspaceBackend::focusedWindowId() const {
  const auto monitor = std::ranges::find(m_monitors, m_focusedMonitor, &Monitor::id);
  if (monitor != m_monitors.end() && monitor->focusedWindow != 0) {
    auto windowId = selector(monitor->focusedWindow);
    if (findWindow(windowId) != nullptr) {
      return windowId;
    }
  }
  return std::nullopt;
}

bool BspwmWorkspaceBackend::isFocusedOutput(std::string_view outputName) const {
  const auto* monitor = monitorForName(outputName);
  return monitor != nullptr && monitor->id == m_focusedMonitor;
}

const WorkspaceWindow* BspwmWorkspaceBackend::findWindow(std::string_view id) const {
  const auto match = std::ranges::find(m_windows, id, &WorkspaceWindow::windowId);
  return match != m_windows.end() ? &*match : nullptr;
}

std::shared_ptr<const ToplevelIconPixels> BspwmWorkspaceBackend::windowIcon(const std::string& id) const {
  const auto icon = m_icons.find(id);
  return icon != m_icons.end() ? icon->second : nullptr;
}

void BspwmWorkspaceBackend::focusWindow(const std::string& windowId) { (void)focusWindowById(windowId); }

bool BspwmWorkspaceBackend::focusWindowById(const std::string& windowId, bool /*warpPointer*/) {
  const auto* window = findWindow(windowId);
  if (window == nullptr) {
    return false;
  }
  if (window->minimizeState.has_value()
      && window->minimizeState->minimized
      && !bspc({"bspc", "node", windowId, "-g", "hidden=off"})) {
    return false;
  }
  return bspc({"bspc", "node", "-f", windowId});
}

bool BspwmWorkspaceBackend::closeWindowById(const std::string& windowId) {
  return findWindow(windowId) != nullptr && bspc({"bspc", "node", windowId, "-c"});
}

std::optional<WindowMinimizeState> BspwmWorkspaceBackend::windowMinimizeState(std::string_view windowId) const {
  const auto* window = findWindow(windowId);
  return window != nullptr ? window->minimizeState : std::nullopt;
}

bool BspwmWorkspaceBackend::minimizeWindowById(const std::string& windowId) {
  return findWindow(windowId) != nullptr && bspc({"bspc", "node", windowId, "-g", "hidden=on"});
}

bool BspwmWorkspaceBackend::focusOutput(const std::string& outputName) {
  const auto* monitor = monitorForName(outputName);
  return monitor != nullptr && bspc({"bspc", "monitor", "-f", selector(monitor->id)});
}

bool BspwmWorkspaceBackend::moveWindowToOutput(const std::string& windowId, const std::string& outputName) {
  const auto* monitor = monitorForName(outputName);
  return monitor != nullptr
      && findWindow(windowId) != nullptr
      && bspc({"bspc", "node", windowId, "-m", selector(monitor->id)});
}

bool BspwmWorkspaceBackend::requestSessionExit() { return isAvailable() && bspc({"bspc", "quit"}); }

int BspwmWorkspaceBackend::pollTimeoutMs() const noexcept {
  const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(m_nextRefresh - Clock::now());
  return static_cast<int>(std::max(0ms, remaining).count());
}

void BspwmWorkspaceBackend::dispatchPoll(short revents) {
  if (m_eventFd >= 0 && (revents & POLLIN) != 0) {
    char buffer[4096];
    (void)::recv(m_eventFd, buffer, sizeof(buffer), 0);
    m_nextRefresh = std::min(m_nextRefresh, m_lastRefresh + kMinRefreshInterval);
  }
  if (m_eventFd >= 0 && (revents & (POLLHUP | POLLERR | POLLNVAL)) != 0) {
    ::close(m_eventFd);
    m_eventFd = -1;
    m_nextRefresh = Clock::now();
  }
  if (Clock::now() >= m_nextRefresh) {
    refresh();
  }
}

void BspwmWorkspaceBackend::cleanup() {
  if (m_eventFd >= 0) {
    ::close(m_eventFd);
    m_eventFd = -1;
  }
  if (m_xcb != nullptr) {
    xcb_disconnect(m_xcb);
    m_xcb = nullptr;
  }
  m_monitors.clear();
  m_windows.clear();
  m_icons.clear();
  m_focusedMonitor = 0;
  m_hasFullscreen = false;
}
