#pragma once

#include "core/timer_manager.h"
#include "display/input_events.h"
#include "render/scene/input_area.h"
#include "render/scene/input_dispatcher.h"
#include "shell/display/layer_surface.h"

#include <memory>
#include <string>
#include <vector>

class Application;
class ConfigService;
class RenderContext;
class DisplayConnection;
struct DisplayOutput;
struct OutputHandle;

class HotCorners {
public:
  HotCorners(Application* app);
  ~HotCorners();

  HotCorners(const HotCorners&) = delete;
  HotCorners& operator=(const HotCorners&) = delete;

  void initialize(DisplayConnection& displayConnection, ConfigService* config, RenderContext* renderContext);
  void onOutputChange();
  void onConfigReload();
  bool onPointerEvent(const PointerEvent& event);

private:
  struct Corner {
    std::unique_ptr<LayerSurface> surface;
    std::unique_ptr<Node> sceneRoot;
    InputDispatcher inputDispatcher;
    Timer triggerTimer;
  };

  struct OutputInstance {
    OutputHandle* output = nullptr;
    Corner topLeft;
    Corner topRight;
    Corner bottomLeft;
    Corner bottomRight;
  };

  void ensureSurfaces();
  void destroySurfaces();
  void buildCorner(Corner& corner, int position, const DisplayOutput& monitor);
  void armCorner(Corner& corner, int position, OutputHandle* output);
  void disarmCorner(Corner& corner);
  void triggerAction(const std::string& action, const std::string& command, OutputHandle* output);

  Application* m_app = nullptr;
  DisplayConnection* m_displayConnection = nullptr;
  ConfigService* m_config = nullptr;
  RenderContext* m_renderContext = nullptr;
  bool m_lastEnabled = false;

  std::vector<std::unique_ptr<OutputInstance>> m_instances;
};
