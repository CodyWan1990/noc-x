#pragma once

#include "system/window_state.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <poll.h>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct OutputHandle;

struct Workspace {
  std::string id;
  std::string name;
  std::vector<std::uint32_t> coordinates;
  std::uint32_t index = 0;
  bool active = false;
  bool urgent = false;
  bool occupied = false;
};

struct WorkspaceWindow {
  std::string windowId;
  std::string workspaceKey;
  std::string appId;
  std::string title;
  std::int32_t x = 0;
  std::int32_t y = 0;
  std::string outputName;
  std::optional<WindowMinimizeState> minimizeState;
};

struct ToplevelIconPixels;

struct WorkspaceWindowAssignment {
  std::string windowId;
  std::string workspaceKey;
  std::string appId;
  std::string title;
  std::int32_t x = 0;
  std::int32_t y = 0;
  std::string iconName;
  std::shared_ptr<const ToplevelIconPixels> iconPixels;
  std::optional<WindowMinimizeState> minimizeState;
};

class WorkspaceBackend {
public:
  using ChangeCallback = std::function<void()>;

  virtual ~WorkspaceBackend() = default;

  virtual const char* backendName() const = 0;
  virtual bool isAvailable() const noexcept = 0;
  virtual void setChangeCallback(ChangeCallback callback) = 0;
  virtual void activate(const std::string& id) = 0;
  virtual void activateForOutput(OutputHandle* output, const std::string& id) = 0;
  virtual void activateForOutput(OutputHandle* output, const Workspace& workspace) = 0;
  virtual std::vector<Workspace> all() const = 0;
  virtual std::vector<Workspace> forOutput(OutputHandle* output) const = 0;
  virtual std::unordered_map<std::string, std::vector<std::string>> appIdsByWorkspace(OutputHandle* /*output*/) const {
    return {};
  }
  virtual std::vector<WorkspaceWindow> workspaceWindows(OutputHandle* /*output*/) const { return {}; }
  virtual std::vector<std::string> openOverlayWorkspaceKeys(OutputHandle* /*output*/) const { return {}; }
  virtual void focusWindow(const std::string& /*windowId*/) {}
  virtual std::optional<std::string> focusedExtToplevelIdentifier() const { return std::nullopt; }
  // True only when this compositor is connected and observed publishing the identifier.
  virtual bool publishesExtToplevelIdentity() const noexcept { return false; }
  virtual void cleanup() = 0;

  virtual int pollFd() const noexcept { return -1; }
  virtual short pollEvents() const noexcept { return POLLIN | POLLHUP | POLLERR; }
  virtual int pollTimeoutMs() const noexcept { return -1; }
  virtual void dispatchPoll(short /*revents*/) {}
};

class WorkspaceOutputNameResolver {
public:
  using Resolver = std::function<std::string(OutputHandle*)>;

  virtual ~WorkspaceOutputNameResolver() = default;
  virtual void setOutputNameResolver(Resolver resolver) = 0;
};

class WorkspaceSocketConnector {
public:
  virtual ~WorkspaceSocketConnector() = default;
  [[nodiscard]] virtual bool connectSocket() = 0;
};

namespace compositors {

  class WorkspaceMetadataBackend {
  public:
    using ChangeCallback = std::function<void()>;

    virtual ~WorkspaceMetadataBackend() = default;
    virtual void setChangeCallback(ChangeCallback callback) = 0;
    // Overrides take ownership of the callback.
    // NOLINTNEXTLINE(performance-unnecessary-value-param)
    virtual void setWindowChangeCallback(ChangeCallback callback) { (void)callback; }
    // Overrides take ownership of the callback.
    // NOLINTNEXTLINE(performance-unnecessary-value-param)
    virtual void setOverviewChangeCallback(ChangeCallback callback) { (void)callback; }
    virtual int pollFd() const noexcept { return -1; }
    virtual short pollEvents() const noexcept { return POLLIN | POLLHUP | POLLERR; }
    virtual int pollTimeoutMs() const noexcept { return -1; }
    virtual void dispatchPoll(short /*revents*/) {}
    virtual void apply(std::vector<Workspace>& /*workspaces*/, const std::string& /*outputName*/ = {}) const {}
    virtual std::vector<std::string> workspaceKeys(const std::string& /*outputName*/ = {}) const { return {}; }
    virtual bool hasOnScreenOverlay(const std::string& /*outputName*/ = {}) const { return false; }
    virtual std::unordered_map<std::string, std::vector<std::string>>
    appIdsByWorkspace(const std::string& /*outputName*/ = {}) const {
      return {};
    }
    virtual std::vector<WorkspaceWindow> workspaceWindows(const std::string& /*outputName*/ = {}) const { return {}; }
    virtual bool hasExactWindowIdentity() const noexcept { return false; }
    virtual std::optional<std::string> focusedWindowId() const { return std::nullopt; }
    // Focus a window by its compositor-specific id. Returns true if the backend
    // handled the request (so the caller can skip other focus paths). Named
    // distinctly from WorkspaceBackend::focusWindow so backends that implement
    // both interfaces don't hit a conflicting-return-type override.
    virtual bool focusWindowById(const std::string& /*windowId*/, bool /*warpPointer*/ = false) { return false; }
    virtual bool closeWindowById(const std::string& /*windowId*/) { return false; }
    virtual std::optional<WindowMinimizeState> windowMinimizeState(std::string_view /*windowId*/) const {
      return std::nullopt;
    }
    virtual bool minimizeWindowById(const std::string& /*windowId*/) { return false; }
    virtual bool canTrackOverviewState() const noexcept { return false; }
    virtual bool hasOverviewState() const noexcept { return false; }
    virtual bool isOverviewOpen() const noexcept { return true; }
    virtual void cleanup() = 0;
  };

} // namespace compositors
