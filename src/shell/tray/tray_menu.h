#pragma once

#include "core/timer_manager.h"
#include "dbus/tray/tray_service.h"
#include "render/scene/input_dispatcher.h"
#include "render/scene/node.h"
#include "shell/display/shell_popup.h"
#include "ui/controls/context_menu.h"
#include "ui/controls/scroll_view.h"
#include "ui/popup_chrome.h"

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class ConfigService;
class RenderContext;
class DisplayConnection;
struct KeyboardEvent;
struct PointerEvent;
struct SurfaceHandle;

class TrayMenu {
public:
  TrayMenu() = default;

  void initialize(
      DisplayConnection& displayConnection, ConfigService* config, TrayService* tray, RenderContext* renderContext
  );
  void onTrayChanged();

  void toggleForItem(const std::string& itemId);
  void close();
  void onFontChanged();
  void onThemeChanged();
  void requestLayout();
  void setClosedCallback(std::function<void()> callback);
  bool isOpen() const noexcept { return m_visible; }

  bool onPointerEvent(const PointerEvent& event);
  // Consumes keys while the menu is open (modal grab); Cancel closes it.
  bool onKeyboardEvent(const KeyboardEvent& event);

private:
  struct MenuInstance {
    OutputHandle* output = nullptr;
    std::unique_ptr<ShellPopup> surface;
    std::unique_ptr<Node> sceneRoot;
    popup_chrome::Geometry chrome;
    InputDispatcher inputDispatcher;
    SurfaceHandle* surfaceHandle = nullptr;
    bool pointerInside = false;
    ContextSubmenuDirection submenuDirection = ContextSubmenuDirection::Right;
    ScrollViewState scrollState;
  };

  bool dispatchPointerEvent(const PointerEvent& event, MenuInstance* native);
  void refreshEntries();
  void scheduleEntryRetry(int attempt);
  uint32_t surfaceHeightPx() const;
  uint32_t submenuHeightPx(const std::vector<TrayMenuEntry>& submenuEntries) const;
  bool ownsSurface(SurfaceHandle* surface) const;
  float contentScale() const noexcept;
  float menuWidth() const noexcept;
  void ensureSurface();
  void resizeMainSurfaceToEntries();
  void destroySurface();
  void rebuildScenes();
  void prepareMainMenuFrame(MenuInstance& inst, bool needsUpdate, bool needsLayout);
  void buildScene(MenuInstance& inst, uint32_t width, uint32_t height);
  void openSubmenuAtLevel(std::size_t levelIndex, std::int32_t parentEntryId, float rowCenterY);
  void closeSubmenu();
  void closeSubmenusFrom(std::size_t levelIndex);
  void prepareSubmenuFrame(std::size_t levelIndex, MenuInstance& inst, bool needsUpdate, bool needsLayout);
  void buildSubmenuScene(std::size_t levelIndex, MenuInstance& inst, uint32_t width, uint32_t height);
  std::optional<TrayItemInfo> activeTrayItem() const;
  bool activeItemPinned() const;
  bool toggleActiveItemPinned();

  DisplayConnection* m_displayConnection = nullptr;
  ConfigService* m_config = nullptr;
  TrayService* m_tray = nullptr;
  RenderContext* m_renderContext = nullptr;

  std::string m_activeItemId;
  std::vector<TrayMenuEntry> m_entries;
  std::unique_ptr<MenuInstance> m_instance;

  bool m_visible = false;
  std::string m_lastClosedItemId;
  std::chrono::steady_clock::time_point m_lastCloseTime;

  struct SubmenuLevel {
    std::vector<TrayMenuEntry> entries;
    std::int32_t parentEntryId = 0;
    std::int32_t pendingParentEntryId = 0;
    float pendingRowCenterY = 0.0F;
    std::unique_ptr<MenuInstance> instance;
  };
  std::vector<SubmenuLevel> m_submenuLevels;

  Timer m_retryTimer;
  std::function<void()> m_closedCallback;
};
