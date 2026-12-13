#pragma once

#include "core/timer_manager.h"
#include "render/animation/animation_manager.h"
#include "render/scene/tooltip_content.h"
#include "ui/signal.h"

#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>

class InputArea;
class Node;
class ShellPopup;
class RenderContext;
class Renderer;
class ConfigService;
class DisplayConnection;
struct OutputHandle;

class TooltipManager {
public:
  static TooltipManager& instance();

  void initialize(DisplayConnection& displayConnection, ConfigService* config, RenderContext* renderContext);
  void shutdown();
  void forceDestroy();

  void onHoverChange(InputArea* area, OutputHandle* output);
  void onBarHoverChange(InputArea* area, OutputHandle* output);
  void syncAnchor(InputArea* area);

  void suppressBarTooltipsForPanel(std::string_view panelId);
  void restoreBarTooltipsForPanel(std::string_view panelId);

private:
  TooltipManager() = default;

  enum class State { Idle, Pending, Showing, FadingOut };

  struct Size {
    std::uint32_t w = 0;
    std::uint32_t h = 0;
  };

  void showPopup();
  void handleHoverChange(InputArea* area);
  void scheduleRetargetPopup();
  void scheduleReshow();
  void dismissPopup();
  void scheduleDestroyPopup();
  void destroyPopup();
  bool canRetargetPopup() const;
  void refreshFromArea(InputArea* area);
  void refreshPopupContent();
  void scheduleProviderRefresh();
  Size measureContent(Renderer& renderer, const TooltipContent& content);
  // Configured render scale of m_pendingOutput, for pre-surface measurement.
  float pendingOutputScale() const;
  void buildScene(const TooltipContent& content, float w, float h, float opacity = 0.0F);
  void prepareFrame(bool needsUpdate, bool needsLayout);

  DisplayConnection* m_displayConnection = nullptr;
  ConfigService* m_config = nullptr;
  RenderContext* m_renderContext = nullptr;

  State m_state = State::Idle;
  bool m_reshowQueued = false;
  bool m_retargetQueued = false;
  bool m_destroyScheduled = false;
  bool m_showAfterDestroy = false;
  Timer m_showTimer;
  Timer m_refreshTimer;

  std::unordered_set<std::string> m_suppressedBarTooltipPanels;

  TooltipContent m_pendingContent;
  OutputHandle* m_pendingOutput = nullptr;
  InputArea* m_pendingArea = nullptr;

  OutputHandle* m_activeOutput = nullptr;

  std::unique_ptr<ShellPopup> m_surface;
  AnimationManager m_animations;
  std::unique_ptr<Node> m_sceneRoot;
  AnimationManager::Id m_fadeAnimId = 0;

  Signal<>::ScopedConnection m_paletteConn;
};
