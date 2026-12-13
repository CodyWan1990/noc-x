#pragma once

#include "compositors/workspace_backend.h"

#include <array>
#include <chrono>

struct xcb_connection_t;

class BspwmWorkspaceBackend final : public WorkspaceBackend,
                                    public WorkspaceOutputNameResolver,
                                    public compositors::WorkspaceMetadataBackend {
public:
  using OutputGeometry = std::array<std::int32_t, 4>;
  using OutputGeometryResolver = std::function<std::optional<OutputGeometry>(std::string_view)>;

  ~BspwmWorkspaceBackend() override;

  static std::string socketPath();
  void initialize();
  const char* backendName() const override { return "bspwm"; }
  bool isAvailable() const noexcept override { return m_eventFd >= 0; }
  void setOutputNameResolver(Resolver resolver) override;
  void setOutputGeometryResolver(OutputGeometryResolver resolver);
  void setChangeCallback(WorkspaceBackend::ChangeCallback callback) override;
  void setWindowChangeCallback(WorkspaceBackend::ChangeCallback callback) override;
  void activate(const std::string& id) override;
  void activateForOutput(OutputHandle* output, const std::string& id) override;
  void activateForOutput(OutputHandle* output, const Workspace& workspace) override;
  void activateOnOutput(const std::string& outputName, const std::string& id);
  std::vector<Workspace> all() const override;
  std::vector<Workspace> forOutput(OutputHandle* output) const override;
  void apply(std::vector<Workspace>& workspaces, const std::string& outputName) const override;
  std::vector<std::string> workspaceKeys(const std::string& outputName) const override;
  std::unordered_map<std::string, std::vector<std::string>> appIdsByWorkspace(OutputHandle* output) const override;
  std::unordered_map<std::string, std::vector<std::string>>
  appIdsByWorkspace(const std::string& outputName) const override;
  std::vector<WorkspaceWindow> workspaceWindows(OutputHandle* output) const override;
  std::vector<WorkspaceWindow> workspaceWindows(const std::string& outputName) const override;
  const WorkspaceWindow* findWindow(std::string_view id) const;
  std::shared_ptr<const ToplevelIconPixels> windowIcon(const std::string& id) const;
  bool hasExactWindowIdentity() const noexcept override { return isAvailable(); }
  bool hasFullscreenToplevel() const noexcept { return m_hasFullscreen; }
  std::optional<std::string> focusedWindowId() const override;
  bool isFocusedOutput(std::string_view outputName) const;
  std::function<void()> reserveDockSpace(std::string_view outputName, std::string_view edge, int depth) const;
  void focusWindow(const std::string& windowId) override;
  bool focusWindowById(const std::string& windowId, bool warpPointer = false) override;
  bool closeWindowById(const std::string& windowId) override;
  std::optional<WindowMinimizeState> windowMinimizeState(std::string_view windowId) const override;
  bool minimizeWindowById(const std::string& windowId) override;
  bool focusOutput(const std::string& outputName);
  bool moveWindowToOutput(const std::string& windowId, const std::string& outputName);
  bool requestSessionExit();

  int pollFd() const noexcept override { return m_eventFd; }
  short pollEvents() const noexcept override { return POLLIN | POLLHUP | POLLERR; }
  int pollTimeoutMs() const noexcept override;
  void dispatchPoll(short revents) override;
  void cleanup() override;

  bool parseState(std::string_view payload);

private:
  struct Monitor {
    std::uint32_t id = 0;
    std::string name;
    OutputGeometry geometry{};
    std::vector<Workspace> workspaces;
    std::uint32_t focusedWindow = 0;
  };

  std::string outputName(OutputHandle* output) const;
  const Monitor* monitorForName(std::string_view name) const;
  bool connectSocket();
  void refresh();
  void fillWindowMetadata();

  Resolver m_outputNameResolver;
  OutputGeometryResolver m_outputGeometryResolver;
  WorkspaceBackend::ChangeCallback m_changeCallback;
  WorkspaceBackend::ChangeCallback m_windowChangeCallback;
  std::vector<Monitor> m_monitors;
  std::vector<WorkspaceWindow> m_windows;
  std::unordered_map<std::string, std::shared_ptr<const ToplevelIconPixels>> m_icons;
  std::uint32_t m_focusedMonitor = 0;
  bool m_hasFullscreen = false;
  xcb_connection_t* m_xcb = nullptr;
  std::uint32_t m_windowNameAtom = 0;
  std::uint32_t m_utf8Atom = 0;
  std::uint32_t m_iconAtom = 0;
  std::uint64_t m_iconSerial = 0;
  int m_eventFd = -1;
  std::chrono::steady_clock::time_point m_lastRefresh;
  std::chrono::steady_clock::time_point m_nextRefresh;
};
