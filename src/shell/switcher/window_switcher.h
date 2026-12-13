#pragma once

#include "core/timer_manager.h"
#include "display/input_events.h"
#include "shell/switcher/window_switcher_shortcut_state.h"
#include "shell/switcher/window_switcher_tile.h"
#include "system/icon_resolver.h"

#include <cstddef>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class CompositorPlatform;
class ConfigService;
class IpcService;
class RenderContext;
class DisplayConnection;
struct OutputHandle;

// Session-scoped override of the [shell.window_switcher] window filters, set per invocation by the IPC command.
enum class WindowSwitcherScope : std::uint8_t {
  None,
  All,
  Output,
  Workspace,
  Current,
};

// Fullscreen keyboard-driven switcher with selectable preview presentations.
class WindowSwitcher {
public:
  WindowSwitcher();
  ~WindowSwitcher();

  void initialize(
      DisplayConnection& displayConnection, RenderContext* renderContext, CompositorPlatform& platform,
      ConfigService* config
  );
  void registerIpc(IpcService& ipc);
  void onConfigReload();
  void onOutputChange();
  void onToplevelChange();
  void show(OutputHandle* output);

  bool isActive() const noexcept { return m_active; }
  bool onPointerEvent(const PointerEvent& event);
  bool onKeyboardEvent(const KeyboardEvent& event);
  void onKeyboardModifiers(std::uint32_t modifiers);

private:
  struct Instance;

  void hide();
  void refreshWindows();
  void setSelectedIndex(std::size_t index);
  void cycleSelection(int delta);
  void navigateGridRow(int delta);
  void activateSelected();
  void closeWindowAt(std::size_t index);
  void requestSceneUpdate();
  void startThumbnailCaptures();
  void enqueueMissingThumbnailCaptures();
  std::optional<ThumbnailTarget> currentThumbnailTarget() const;
  void captureNextThumbnail();
  void cancelThumbnailCaptures();
  bool matchesTrigger(const KeyboardEvent& event) const noexcept;
  bool isModifierRelease(const KeyboardEvent& event) const noexcept;
  void ensureSurface();
  void destroySurface();
  void prepareFrame(Instance& instance, bool needsUpdate, bool needsLayout);
  void buildScene(Instance& instance, std::uint32_t width, std::uint32_t height);
  void positionPanel(Instance& instance, float screenW, float screenH);
  void syncSelection(bool animate);
  void prioritizeSelectedThumbnail();
  bool mruEnabled() const;
  void recordFocusedWindow();
  void promoteMruKey(const std::string& key);
  void showFromShortcut(OutputHandle* output, std::uint32_t modifiers);
  void showWithDirection(OutputHandle* output, int direction);
  void captureShortcutModifiers(std::uint32_t modifiers);
  void scheduleShortcutModifierReleaseCheck();
  void completeShortcutModifierReleaseCheck();

  DisplayConnection* m_displayConnection = nullptr;
  RenderContext* m_renderContext = nullptr;
  CompositorPlatform* m_platform = nullptr;
  ConfigService* m_config = nullptr;

  Instance* m_instance = nullptr;
  IconResolver m_iconResolver;
  std::vector<WindowSwitcherEntry> m_windows;
  struct ThumbnailRequest {
    std::string windowKey;
    ThumbnailTarget target;
  };
  std::deque<ThumbnailRequest> m_thumbnailQueue;
  Timer m_x11ThumbnailTimer;
  ThumbnailTarget m_thumbnailTarget;
  std::deque<std::string> m_mruKeys;
  std::size_t m_selectedIndex = 0;
  std::size_t m_gridFirstRow = 0;
  OutputHandle* m_output = nullptr;
  WindowSwitcherShortcutState m_shortcutState;
  std::uint64_t m_shortcutSessionGeneration = 0;
  WindowSwitcherScope m_scopeOverride = WindowSwitcherScope::None;
  bool m_active = false;
  bool m_shortcutSession = false;
};
