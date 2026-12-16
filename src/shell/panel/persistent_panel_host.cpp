#include "shell/panel/persistent_panel_host.h"

#include "compositors/compositor_platform.h"
#include "config/config_service.h"
#include "core/deferred_call.h"
#include "core/input/keybind_matcher.h"
#include "core/log.h"
#include "core/ui_phase.h"
#include "render/render_context.h"
#include "render/scene/node.h"
#include "scripting/plugin_panel_shell.h"
#include "shell/panel/panel.h"
#include "shell/panel/panel_surface_style.h"
#include "shell/screen_position.h"
#include "shell/tooltip/tooltip_manager.h"
#include "ui/builders.h"
#include "ui/controls/box.h"
#include "ui/controls/flex.h"
#include "ui/controls/select_dropdown_popup.h"
#include "ui/palette.h"
#include "ui/style.h"
#include "ui/surface_shadow.h"
#include "x11/x11_toplevel.h"

#include <algorithm>
#include <cmath>
#include <linux/input-event-codes.h>
#include <utility>

namespace {

  constexpr Logger kLog("persistent-panel");

  // Gap between the panel and the screen edge it is pinned to.
  std::int32_t screenPadding() { return static_cast<std::int32_t>(Style::spaceSm); }

} // namespace

PersistentPanelHost::PersistentPanelHost() = default;

PersistentPanelHost::~PersistentPanelHost() {
  m_panelClosedCallback = nullptr;
  closeAll();
}

void PersistentPanelHost::initialize(
    CompositorPlatform& platform, ConfigService* config, RenderContext* renderContext
) {
  m_platform = &platform;
  m_config = config;
  m_renderContext = renderContext;
}

void PersistentPanelHost::registerPanel(const std::string& id, std::unique_ptr<Panel> content) {
  m_panels[id] = std::move(content);
}

void PersistentPanelHost::setPanelClosedCallback(std::function<void()> callback) {
  m_panelClosedCallback = std::move(callback);
}

void PersistentPanelHost::unregisterPanel(const std::string& id) {
  auto it = m_panels.find(id);
  if (it == m_panels.end()) {
    return;
  }
  close(id);
  m_panels.erase(it);
}

bool PersistentPanelHost::hasPanel(std::string_view id) const noexcept { return m_panels.contains(std::string(id)); }

void PersistentPanelHost::appendPanelIds(std::vector<std::string>& out) const {
  for (const auto& entry : m_panels) {
    out.push_back(entry.first);
  }
}

bool PersistentPanelHost::isOpen(std::string_view id) const noexcept {
  return std::ranges::any_of(m_instances, [&](const auto& instance) { return instance->id == id; });
}

std::optional<LayerPopupParentContext> PersistentPanelHost::popupParentContext(std::string_view id) const noexcept {
  const auto it = std::ranges::find_if(m_instances, [&](const auto& instance) { return instance->id == id; });
  if (it == m_instances.end() || (*it)->surface == nullptr) {
    return std::nullopt;
  }
  const auto& instance = **it;
  SurfaceHandle* surface = instance.surface->surfaceHandle();
  const std::uint32_t width = instance.surface->width();
  const std::uint32_t height = instance.surface->height();
  if (surface == nullptr || width == 0 || height == 0) {
    return std::nullopt;
  }
  return LayerPopupParentContext{
      .surface = surface,
      .output = instance.output,
      .width = width,
      .height = height,
  };
}

SurfaceLayer PersistentPanelHost::resolveLayer(const Panel& panel) const {
  if (m_config != nullptr && scripting::panelLayerFollowsFloating(panel.panelLayerToken())) {
    return surfaceLayerFromConfig(m_config->config().shell.panel.floatingLayer);
  }
  return panel.layer();
}

PersistentPanelHost::Instance* PersistentPanelHost::findInstance(std::string_view id) noexcept {
  for (auto& instance : m_instances) {
    if (instance->id == id) {
      return instance.get();
    }
  }
  return nullptr;
}

PersistentPanelHost::Instance* PersistentPanelHost::findInstanceForSurface(SurfaceHandle* surface) noexcept {
  if (surface == nullptr) {
    return nullptr;
  }
  for (auto& instance : m_instances) {
    if (instance->surface != nullptr && instance->surface->surfaceHandle() == surface) {
      return instance.get();
    }
  }
  return nullptr;
}

void PersistentPanelHost::configureSurface(Instance* raw) {
  raw->surface->setRenderContext(m_renderContext);
  raw->surface->setAnimationManager(&raw->animations);
  raw->surface->setConfigureCallback([raw](std::uint32_t /*width*/, std::uint32_t /*height*/) {
    if (raw->selectPopup) {
      raw->selectPopup->closeSelectDropdown();
    }
    raw->surface->requestLayout();
  });
  raw->surface->setPrepareFrameCallback([this, raw](bool needsUpdate, bool needsLayout) {
    prepareFrame(*raw, needsUpdate, needsLayout);
  });
  raw->surface->setFrameTickCallback([this, raw](float deltaMs) {
    if (raw->panel == nullptr || raw->surface == nullptr || m_renderContext == nullptr) {
      return;
    }
    m_renderContext->makeCurrent(raw->surface->renderTarget());
    raw->panel->onFrameTick(deltaMs, raw->surface->renderTarget().renderer());
  });
}

void PersistentPanelHost::open(
    const std::string& id, OutputHandle* output, std::string_view context, const DisplayOutput* native
) {
  if (m_platform == nullptr || m_renderContext == nullptr || m_config == nullptr) {
    return;
  }
  auto panelIt = m_panels.find(id);
  if (panelIt == m_panels.end()) {
    return;
  }
  if (auto* instance = findInstance(id)) {
    if (instance->window) {
      instance->window->focus();
    }
    return;
  }
  if (!native && output == nullptr) {
    kLog.warn("no output for \"{}\"", id);
    return;
  }

  Panel* panel = panelIt->second.get();
  panel->setContentScale(shell::panel_surface::contentScale(m_config));
  panel->setPendingOpenContext(context);

  const auto* outputHandle = native ? native : m_platform->findOutputByHandle(output);
  const auto outputWidth = outputHandle != nullptr ? static_cast<std::int32_t>(outputHandle->logicalWidth) : 0;
  const auto outputHeight = outputHandle != nullptr ? static_cast<std::int32_t>(outputHandle->logicalHeight) : 0;

  auto panelWidth = static_cast<std::uint32_t>(std::max(1.0F, std::round(panel->preferredWidth())));
  auto panelHeight = static_cast<std::uint32_t>(std::max(1.0F, std::round(panel->preferredHeight())));
  const auto padding = screenPadding();
  if (outputWidth > 0) {
    panelWidth = std::min(panelWidth, static_cast<std::uint32_t>(std::max(1, outputWidth - padding * 2)));
  }
  if (outputHeight > 0) {
    panelHeight = std::min(panelHeight, static_cast<std::uint32_t>(std::max(1, outputHeight - padding * 2)));
  }

  auto instance = std::make_unique<Instance>();
  instance->id = id;
  instance->panel = panel;
  instance->output = output;
  auto* raw = instance.get();
  if (!panel->windowTitle().empty()) {
    auto& display = m_platform->displayConnection();
    if (!native || !display.x11Connection || !display.x11Egl) {
      kLog.warn("no X11 display for \"{}\"", id);
      return;
    }
    auto window = std::make_unique<x11::Toplevel>(display);
    instance->window = window.get();
    instance->surface = std::move(window);
    instance->fillWidth = instance->fillHeight = true;
    configureSurface(raw);
    instance->window->setClosedCallback([this, id] { close(id); });
    const auto scale = panel->contentScale();
    const x11::ToplevelConfig config{
        .width = panelWidth,
        .height = panelHeight,
        .minWidth = std::min(panelWidth, static_cast<std::uint32_t>(460 * scale)),
        .minHeight = std::min(panelHeight, static_cast<std::uint32_t>(400 * scale)),
        .title = "Noc-X - " + std::string(panel->windowTitle()),
    };
    if (!instance->window->open(
            config, {native->logicalX, native->logicalY, outputWidth, outputHeight},
            [this, raw](const PointerEvent& event) { dispatchPointerEvent(raw, event); },
            [this, raw](const KeyboardEvent& event) { dispatchKeyboardEvent(raw, event); }
        )) {
      kLog.warn("failed to open window for \"{}\"", id);
      return;
    }
    m_instances.push_back(std::move(instance));
    return;
  }

  const auto bleed = shell::panel_surface::bleed(panel->hasDecoration(), m_config->config().shell.shadow);
  const bool fillWidth = panel->fillsWidth();
  const bool fillHeight = panel->fillsHeight();
  // Screen-position placement only: a persistent panel has no bar to anchor to.
  const std::string position = panel->panelScreenPosition();
  const bool centered = position == "center" || position == "auto";
  std::uint32_t anchor = SurfaceAnchor::Top | SurfaceAnchor::Left;
  std::int32_t marginTop = 0;
  std::int32_t marginRight = 0;
  std::int32_t marginBottom = 0;
  std::int32_t marginLeft = 0;
  if (centered) {
    marginLeft = (outputWidth - static_cast<std::int32_t>(panelWidth)) / 2 - bleed.left;
    marginTop = (outputHeight - static_cast<std::int32_t>(panelHeight)) / 2 - bleed.up;
  } else {
    const auto placed = shell::screenPositionAnchor(position, padding);
    anchor = placed.anchor;
    marginTop = placed.marginTop;
    marginRight = placed.marginRight;
    marginBottom = placed.marginBottom;
    marginLeft = placed.marginLeft;
    if ((anchor & SurfaceAnchor::Left) != 0) {
      marginLeft -= bleed.left;
    } else if ((anchor & SurfaceAnchor::Right) != 0) {
      marginRight -= bleed.right;
    }
    if ((anchor & SurfaceAnchor::Top) != 0) {
      marginTop -= bleed.up;
    } else if ((anchor & SurfaceAnchor::Bottom) != 0) {
      marginBottom -= bleed.down;
    }
  }

  std::uint32_t requestedWidth = shell::panel_surface::surfaceExtent(panelWidth, bleed.left, bleed.right);
  std::uint32_t requestedHeight = shell::panel_surface::surfaceExtent(panelHeight, bleed.up, bleed.down);
  std::uint32_t fallbackWidth = requestedWidth;
  std::uint32_t fallbackHeight = requestedHeight;
  // A filled axis is dual-anchored with a requested size of 0 so the compositor
  // assigns it, subtracting every exclusive zone on the output.
  if (fillWidth) {
    anchor |= SurfaceAnchor::Left | SurfaceAnchor::Right;
    marginLeft = padding - bleed.left;
    marginRight = padding - bleed.right;
    requestedWidth = 0;
    fallbackWidth = static_cast<std::uint32_t>(std::max(1, outputWidth - marginLeft - marginRight));
  }
  if (fillHeight) {
    anchor |= SurfaceAnchor::Top | SurfaceAnchor::Bottom;
    marginTop = padding - bleed.up;
    marginBottom = padding - bleed.down;
    requestedHeight = 0;
    fallbackHeight = static_cast<std::uint32_t>(std::max(1, outputHeight - marginTop - marginBottom));
  }

  instance->insetX = bleed.left;
  instance->insetY = bleed.up;
  instance->bleedRight = bleed.right;
  instance->bleedBottom = bleed.down;
  instance->visualWidth = panelWidth;
  instance->visualHeight = panelHeight;
  instance->fillWidth = fillWidth;
  instance->fillHeight = fillHeight;

  auto surfaceConfig = LayerSurfaceConfig{
      .nameSpace = "noctalia-panel",
      .layer = resolveLayer(*panel),
      .anchor = anchor,
      .width = requestedWidth,
      .height = requestedHeight,
      // Never reserve space: a persistent panel overlays the workspace.
      .exclusiveZone = 0,
      .marginTop = marginTop,
      .marginRight = marginRight,
      .marginBottom = marginBottom,
      .marginLeft = marginLeft,
      .keyboard = panel->keyboardMode(),
      .defaultWidth = fallbackWidth,
      .defaultHeight = fallbackHeight,
      .prewarmBlur = true,
  };

  auto layer = std::make_unique<LayerSurface>(m_platform->displayConnection(), std::move(surfaceConfig));
  instance->layer = layer.get();
  instance->surface = std::move(layer);
  configureSurface(raw);
  const bool ok = native ? instance->layer->initialize(
                               *native, [this, raw](const PointerEvent& event) { dispatchPointerEvent(raw, event); }
                           )
                         : instance->layer->initialize(output);
  if (!ok) {
    kLog.warn("failed to initialize surface for \"{}\"", id);
    return;
  }

  if (native && panel->keyboardMode() == SurfaceKeyboard::Exclusive) {
    instance->layer->grabX11Input(false, [this, raw](const KeyboardEvent& event) {
      dispatchKeyboardEvent(raw, event);
    });
  }
  instance->surface->setInputRegion(
      {InputRect{instance->insetX, instance->insetY, static_cast<int>(panelWidth), static_cast<int>(panelHeight)}}
  );
  instance->layer->setBlurRegion({});
  instance->surface->requestRedraw();

  m_instances.push_back(std::move(instance));
  kLog.debug("opened \"{}\"", id);
}

void PersistentPanelHost::close(const std::string& id) {
  auto it = std::ranges::find_if(m_instances, [&](const auto& instance) { return instance->id == id; });
  if (it == m_instances.end()) {
    return;
  }
  destroyInstance(it);
}

void PersistentPanelHost::closeAll() {
  while (!m_instances.empty()) {
    destroyInstance(std::prev(m_instances.end()));
  }
}

void PersistentPanelHost::destroyInstance(std::vector<std::unique_ptr<Instance>>::iterator it) {
  auto instance = std::move(*it);
  m_instances.erase(it);

  instance->animations.cancelAll();
  instance->inputDispatcher.setSceneRoot(nullptr);
  TooltipManager::instance().restoreBarTooltipsForPanel(instance->id);
  TooltipManager::instance().forceDestroy();
  if (instance->panel != nullptr) {
    instance->panel->onClose();
  }
  instance->contentNode = nullptr;
  instance->bgNode = nullptr;
  instance->shadowNode = nullptr;
  if (instance->selectPopup) {
    instance->selectPopup->closeSelectDropdown();
  }
  instance->sceneRoot.reset();
  instance->selectPopup.reset();
  instance->surface.reset();
  kLog.debug("closed \"{}\"", instance->id);
  if (m_panelClosedCallback) {
    m_panelClosedCallback();
  }
}

void PersistentPanelHost::toggle(const std::string& id, OutputHandle* output, std::string_view context) {
  if (isOpen(id)) {
    close(id);
    return;
  }
  open(id, output, context);
}

void PersistentPanelHost::buildScene(Instance& instance, std::uint32_t width, std::uint32_t height) {
  uiAssertNotRendering("PersistentPanelHost::buildScene");
  if (m_renderContext == nullptr || instance.panel == nullptr || instance.sceneRoot != nullptr) {
    return;
  }

  const bool hasDecoration = instance.panel->hasDecoration();
  instance.sceneRoot = ui::node({});
  instance.sceneRoot->setAnimationManager(&instance.animations);
  instance.sceneRoot->setSize(static_cast<float>(width), static_cast<float>(height));

  const auto& shadowConfig = m_config->config().shell.shadow;
  if (instance.window) {
    instance.selectPopup = std::make_unique<SelectDropdownPopup>(m_platform->displayConnection(), *m_renderContext);
    instance.selectPopup->setShadowConfig(shadowConfig);
    instance.selectPopup->setNativeSurfaceFactory(instance.window->menuFactory());
    instance.sceneRoot->setPopupContext(instance.selectPopup.get());
  } else if (hasDecoration && surface_shadow::enabled(true, shadowConfig)) {
    auto shadow = ui::box({});
    instance.shadowNode = static_cast<Box*>(instance.sceneRoot->addChild(std::move(shadow)));
    instance.shadowNode->setZIndex(-1);
    instance.shadowNode->setVisible(m_config->config().shell.panel.shadow);
  }

  const float backgroundOpacity = shell::panel_surface::backgroundOpacity(m_config);
  if (instance.window) {
    const float opacity = m_config->config().shell.settingsWindowTranslucent ? 0.8F : 1.0F;
    instance.sceneRoot->addChild(
        ui::box({.out = &instance.bgNode, .fill = colorSpecFromRole(ColorRole::Surface, opacity)})
    );
    const auto scale = instance.panel->contentScale();
    instance.sceneRoot->addChild(
        ui::row(
            {.out = &instance.header, .align = FlexAlign::Center},
            ui::label({
                .text = std::string(instance.panel->windowTitle()),
                .fontSize = Style::fontSizeTitle * scale,
                .fontWeight = FontWeight::Bold,
                .color = colorSpecFromRole(ColorRole::OnSurface),
                .flexGrow = 1.0F,
            }),
            ui::button({
                .glyph = "close",
                .glyphSize = Style::fontSizeBody * scale,
                .followsCloseButtons = true,
                .minWidth = Style::controlHeightSm * scale,
                .minHeight = Style::controlHeightSm * scale,
                .padding = Style::spaceXs * scale,
                .onClick = [this, id = instance.id] { DeferredCall::callLater([this, id] { close(id); }); },
            })
        )
    );
  } else if (hasDecoration) {
    auto bg = ui::box({});
    bg->setPanelStyle(m_config->config().shell.panel.borders);
    bg->setFill(colorSpecFromRole(ColorRole::Surface, backgroundOpacity));
    if (m_config->config().shell.panel.borders) {
      bg->setBorder(
          shell::panel_surface::borderColor(m_config, backgroundOpacity), shell::panel_surface::borderWidth(m_config)
      );
    }
    instance.bgNode = static_cast<Box*>(instance.sceneRoot->addChild(std::move(bg)));
  }

  auto contentWrapper = ui::node({});
  instance.contentNode = contentWrapper.get();
  instance.panel->setAnimationManager(&instance.animations);
  instance.panel->setPanelCardOpacity(shell::panel_surface::cardOpacity(m_config, backgroundOpacity));
  instance.panel->create();
  instance.panel->onOpen(instance.panel->pendingOpenContext());
  instance.panel->setPendingOpenContext({});
  if (instance.panel->root() != nullptr) {
    contentWrapper->addChild(instance.panel->releaseRoot());
  }
  instance.sceneRoot->addChild(std::move(contentWrapper));

  auto* raw = &instance;
  instance.inputDispatcher.setSceneRoot(instance.sceneRoot.get());
  instance.inputDispatcher.setCursorShapeCallback([this](std::uint32_t serial, std::uint32_t shape) {
    m_platform->setCursorShape(serial, shape);
  });
  instance.inputDispatcher.setHoverChangeCallback([raw](InputArea* /*old*/, InputArea* next) {
    if (raw->surface != nullptr) {
      TooltipManager::instance().onHoverChange(next, raw->output);
    }
  });
  instance.inputDispatcher.setFocusChangeCallback([raw](InputArea* /*old*/, InputArea* next) {
    if (raw->panel != nullptr && next != nullptr) {
      raw->panel->scrollFocusedInputIntoView(next);
    }
  });

  instance.surface->setSceneRoot(instance.sceneRoot.get());

  if (auto* focusArea = instance.panel->initialFocusArea(); focusArea != nullptr) {
    instance.inputDispatcher.setFocus(focusArea);
  }
}

void PersistentPanelHost::layoutScene(Instance& instance, std::uint32_t width, std::uint32_t height) {
  if (instance.sceneRoot == nullptr || instance.panel == nullptr) {
    return;
  }
  const auto w = static_cast<float>(width);
  const auto h = static_cast<float>(height);
  instance.sceneRoot->setSize(w, h);

  // Honor the compositor-configured surface size: a filled axis derives its visual
  // size from the configure, and a fixed axis configured smaller than requested
  // lays out at the configured size instead of overflowing the buffer.
  const std::int32_t availW = static_cast<std::int32_t>(width) - instance.insetX - instance.bleedRight;
  const std::int32_t availH = static_cast<std::int32_t>(height) - instance.insetY - instance.bleedBottom;
  if (availW > 0 && (instance.fillWidth || instance.visualWidth > static_cast<std::uint32_t>(availW))) {
    instance.visualWidth = static_cast<std::uint32_t>(availW);
  }
  if (availH > 0 && (instance.fillHeight || instance.visualHeight > static_cast<std::uint32_t>(availH))) {
    instance.visualHeight = static_cast<std::uint32_t>(availH);
  }
  if (instance.layer) {
    instance.layer->setInputRegion({InputRect{
        instance.insetX, instance.insetY, static_cast<int>(instance.visualWidth),
        static_cast<int>(instance.visualHeight)
    }});
  }

  const auto panelX = static_cast<float>(instance.insetX);
  const auto panelY = static_cast<float>(instance.insetY);
  const float panelW = instance.visualWidth > 0 ? static_cast<float>(instance.visualWidth) : w;
  const float panelH = instance.visualHeight > 0 ? static_cast<float>(instance.visualHeight) : h;

  if (instance.shadowNode != nullptr) {
    const auto& shadowConfig = m_config->config().shell.shadow;
    const bool panelShadow = m_config->config().shell.panel.shadow && surface_shadow::enabled(true, shadowConfig);
    instance.shadowNode->setVisible(panelShadow);
    const auto shadowOff = shadowConfig.offset();
    instance.shadowNode->setPosition(
        panelX + static_cast<float>(shadowOff.x), panelY + static_cast<float>(shadowOff.y)
    );
    instance.shadowNode->setSize(panelW, panelH);
    if (panelShadow) {
      const float radius = Style::scaledRadiusXl(instance.panel->contentScale());
      instance.shadowNode->setStyle(
          surface_shadow::style(
              shadowConfig, shell::panel_surface::backgroundOpacity(m_config),
              surface_shadow::Shape{.radius = Radii{radius, radius, radius, radius}}
          )
      );
    }
  }

  if (instance.bgNode != nullptr) {
    instance.bgNode->setPosition(panelX, panelY);
    instance.bgNode->setSize(panelW, panelH);
  }

  const float scale = instance.panel->contentScale();
  const float padding =
      instance.header ? Style::spaceLg * scale : (instance.panel->hasDecoration() ? scale * Style::panelPadding : 0.0F);
  const float headerHeight = instance.header ? Style::controlHeight * scale : 0.0F;
  const float contentWidth = std::max(1.0F, panelW - padding * 2.0F);
  const float contentHeight = std::max(1.0F, panelH - padding * 2.0F - headerHeight);
  Renderer& renderer = instance.surface->renderTarget().renderer();
  {
    UiPhaseScope updatePhase(UiPhase::Update);
    instance.panel->update(renderer);
  }
  {
    UiPhaseScope layoutPhase(UiPhase::Layout);
    if (instance.header) {
      instance.header->setPosition(padding, padding * 0.5F);
      instance.header->setSize(contentWidth, headerHeight);
      instance.header->layout(renderer);
    }
    instance.panel->layout(renderer, contentWidth, contentHeight);
  }
  if (instance.contentNode != nullptr) {
    instance.contentNode->setPosition(panelX + padding, panelY + padding + headerHeight);
    instance.contentNode->setSize(contentWidth, contentHeight);
  }
  if (auto* area = instance.panel->takePendingFocusArea(); area != nullptr) {
    instance.inputDispatcher.setFocus(area);
  }
  if (instance.pointerInside) {
    instance.inputDispatcher.syncPointerHover();
  }
}

void PersistentPanelHost::prepareFrame(Instance& instance, bool needsUpdate, bool needsLayout) {
  if (m_renderContext == nullptr || instance.surface == nullptr || instance.panel == nullptr) {
    return;
  }
  m_renderContext->makeCurrent(instance.surface->renderTarget());
  Renderer& renderer = instance.surface->renderTarget().renderer();

  const auto width = instance.surface->width();
  const auto height = instance.surface->height();
  const bool needsSceneBuild = instance.sceneRoot == nullptr
      || static_cast<std::uint32_t>(std::round(instance.sceneRoot->width())) != width
      || static_cast<std::uint32_t>(std::round(instance.sceneRoot->height())) != height;

  if (needsSceneBuild) {
    buildScene(instance, width, height);
    layoutScene(instance, width, height);
    return;
  }

  if (needsUpdate) {
    UiPhaseScope updatePhase(UiPhase::Update);
    instance.panel->update(renderer);
  }
  if (needsLayout) {
    layoutScene(instance, width, height);
    return;
  }
  if (needsUpdate) {
    if (auto* area = instance.panel->takePendingFocusArea(); area != nullptr) {
      instance.inputDispatcher.setFocus(area);
    }
  }
}

bool PersistentPanelHost::onPointerEvent(const PointerEvent& event) {
  if (m_instances.empty()) {
    return false;
  }
  Instance* instance = findInstanceForSurface(event.surface);
  if (instance == nullptr) {
    // Motion/axis carry no surface on some compositors; route to whichever
    // instance the pointer last entered.
    for (auto& candidate : m_instances) {
      if (candidate->pointerInside) {
        instance = candidate.get();
        break;
      }
    }
  }
  if (instance == nullptr) {
    return false;
  }

  return dispatchPointerEvent(instance, event);
}

bool PersistentPanelHost::dispatchPointerEvent(Instance* instance, const PointerEvent& event) {
  if (instance->layer && instance->panel->keyboardMode() == SurfaceKeyboard::OnDemand) {
    if (event.type == PointerEvent::Type::Button && event.pressed) {
      instance->layer->grabX11Input(false, [this, instance](const KeyboardEvent& key) {
        dispatchKeyboardEvent(instance, key);
      });
    } else if (event.type == PointerEvent::Type::Leave) {
      instance->layer->releaseX11Input();
    }
  }
  switch (event.type) {
  case PointerEvent::Type::Enter:
    instance->pointerInside = true;
    instance->inputDispatcher.pointerEnter(static_cast<float>(event.sx), static_cast<float>(event.sy), event.serial);
    break;
  case PointerEvent::Type::Leave:
    instance->pointerInside = false;
    instance->inputDispatcher.pointerLeave();
    break;
  case PointerEvent::Type::Motion:
    if (!instance->pointerInside) {
      return false;
    }
    instance->inputDispatcher.pointerMotion(static_cast<float>(event.sx), static_cast<float>(event.sy), 0);
    break;
  case PointerEvent::Type::Button:
    if (!instance->pointerInside) {
      return false;
    }
    if (instance->header && event.pressed && event.button == BTN_LEFT && event.sy < instance->contentNode->y()) {
      instance->inputDispatcher.pointerMotion(static_cast<float>(event.sx), static_cast<float>(event.sy), event.serial);
      if (instance->inputDispatcher.hoveredArea() == nullptr) {
        instance->window->move();
        return true;
      }
    }
    instance->inputDispatcher.pointerButton(
        static_cast<float>(event.sx), static_cast<float>(event.sy), event.button, event.pressed, event.serial,
        event.time, event.touch
    );
    break;
  case PointerEvent::Type::Axis:
    if (!instance->pointerInside) {
      return false;
    }
    instance->inputDispatcher.pointerAxis(
        static_cast<float>(event.sx), static_cast<float>(event.sy), event.axis, event.axisSource, event.axisValue,
        event.axisDiscrete, event.axisValue120, event.axisLines
    );
    break;
  }

  if (instance->sceneRoot != nullptr && (instance->sceneRoot->paintDirty() || instance->sceneRoot->layoutDirty())) {
    if (instance->sceneRoot->layoutDirty() && !instance->panel->deferPointerRelayout()) {
      instance->surface->requestLayout();
    } else {
      instance->surface->requestRedraw();
    }
  }
  return true;
}

void PersistentPanelHost::onKeyboardFocusLost(SurfaceHandle* surface) {
  Instance* instance = findInstanceForSurface(surface);
  if (instance != nullptr && instance->panel != nullptr) {
    instance->panel->onKeyboardFocusLost();
  }
}

bool PersistentPanelHost::onKeyboardEvent(const KeyboardEvent& event) {
  if (m_instances.empty() || m_platform == nullptr) {
    return false;
  }
  // Route only to the surface the compositor reports as keyboard-focused. A panel
  // with keyboard_interactivity None never matches, so its keys stay with the app.
  Instance* instance = findInstanceForSurface(m_platform->lastKeyboardSurface());
  if (instance == nullptr || instance->panel == nullptr) {
    return false;
  }

  return dispatchKeyboardEvent(instance, event);
}

bool PersistentPanelHost::dispatchKeyboardEvent(Instance* instance, const KeyboardEvent& event) {
  if (instance->selectPopup && instance->selectPopup->isSelectDropdownOpen()) {
    instance->selectPopup->onKeyboardEvent(event);
    return true;
  }
  if (instance->window && event.pressed && KeybindMatcher::matches(KeybindAction::Cancel, event.sym, event.modifiers)) {
    if (!instance->panel->dismissTransientUi()) {
      close(instance->id);
    }
    return true;
  }
  if (instance->panel->handleGlobalKey(event.sym, event.modifiers, event.pressed, event.preedit, event.repeat)) {
    if (instance->sceneRoot != nullptr && (instance->sceneRoot->paintDirty() || instance->sceneRoot->layoutDirty())) {
      if (instance->sceneRoot->layoutDirty()) {
        instance->surface->requestLayout();
      } else {
        instance->surface->requestRedraw();
      }
    }
    return true;
  }

  instance->inputDispatcher.keyEvent(event.sym, event.utf32, event.modifiers, event.pressed, event.preedit);
  if (instance->sceneRoot != nullptr && (instance->sceneRoot->paintDirty() || instance->sceneRoot->layoutDirty())) {
    if (instance->sceneRoot->layoutDirty()) {
      instance->surface->requestLayout();
    } else {
      instance->surface->requestRedraw();
    }
  }
  return true;
}

void PersistentPanelHost::refreshPanel(std::string_view id) {
  Instance* instance = findInstance(id);
  if (instance == nullptr || instance->surface == nullptr || instance->panel == nullptr) {
    return;
  }
  if (instance->panel->deferExternalRefresh()) {
    return;
  }
  instance->surface->requestUpdate();
}

void PersistentPanelHost::requestAnimationFrame(std::string_view id) {
  Instance* instance = findInstance(id);
  if (instance == nullptr || instance->surface == nullptr) {
    return;
  }
  instance->surface->requestRedraw();
}

void PersistentPanelHost::onConfigReloaded() {
  for (auto& instance : m_instances) {
    if (instance->panel == nullptr) {
      continue;
    }
    const float backgroundOpacity = shell::panel_surface::backgroundOpacity(m_config);
    instance->panel->setContentScale(shell::panel_surface::contentScale(m_config));
    instance->panel->setPanelCardOpacity(shell::panel_surface::cardOpacity(m_config, backgroundOpacity));
    if (instance->window) {
      if (instance->bgNode) {
        const float opacity = m_config->config().shell.settingsWindowTranslucent ? 0.8F : 1.0F;
        instance->bgNode->setFill(colorSpecFromRole(ColorRole::Surface, opacity));
        instance->selectPopup->setShadowConfig(m_config->config().shell.shadow);
      }
      instance->surface->requestLayout();
      continue;
    }
    if (instance->bgNode != nullptr) {
      instance->bgNode->setPanelStyle(m_config->config().shell.panel.borders);
      instance->bgNode->setFill(colorSpecFromRole(ColorRole::Surface, backgroundOpacity));
      if (m_config->config().shell.panel.borders) {
        instance->bgNode->setBorder(
            shell::panel_surface::borderColor(m_config, backgroundOpacity), shell::panel_surface::borderWidth(m_config)
        );
      }
    }
    if (instance->surface != nullptr) {
      instance->layer->setLayer(resolveLayer(*instance->panel));
      instance->surface->requestLayout();
    }
  }
}

void PersistentPanelHost::onIconThemeChanged() {
  for (auto& instance : m_instances) {
    if (instance->panel != nullptr) {
      instance->panel->onIconThemeChanged();
    }
    if (instance->surface != nullptr) {
      instance->surface->requestLayout();
    }
  }
}

void PersistentPanelHost::refresh() {
  for (auto& instance : m_instances) {
    if (instance->surface != nullptr) {
      instance->surface->requestUpdate();
    }
  }
}
