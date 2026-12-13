#include "shell/dialogs/dialog_popup_host.h"

#include "core/deferred_call.h"
#include "core/input/keybind_matcher.h"
#include "core/ui_phase.h"
#include "display/input_events.h"
#include "display_connection.h"
#include "render/render_context.h"
#include "render/scene/node.h"
#include "render/scene/rect_node.h"
#include "shell/display/shell_popup.h"
#include "ui/builders.h"
#include "ui/popup_chrome.h"
#include "ui/popup_parent.h"
#include "ui/style.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <utility>
#include <vector>

namespace {

  // Every live DialogPopupHost, used to resolve parent/child popup relationships
  // across instances that don't own each other (e.g. the editor sheet popup and
  // the app-global glyph/color/file pickers parented to it).
  std::vector<DialogPopupHost*>& activeDialogHosts() {
    static std::vector<DialogPopupHost*> hosts;
    return hosts;
  }

} // namespace

DialogPopupHost::DialogPopupHost() { activeDialogHosts().push_back(this); }

DialogPopupHost::~DialogPopupHost() {
  auto& hosts = activeDialogHosts();
  std::erase(hosts, this);
  // Subclass destructors are responsible for calling destroyPopup() before
  // their own members go away — by the time we reach this destructor the
  // subclass vtable has already been replaced and any virtual hook would
  // dispatch to the base no-op, not the subclass override.
  assert(m_surface == nullptr && "subclass must call destroyPopup() in its destructor");
}

void DialogPopupHost::closeChildPopups() {
  SurfaceHandle* const self = surfaceHandle();
  if (self == nullptr) {
    return;
  }
  // Snapshot: cancelling a child mutates the registry (and may recurse into
  // grandchildren) while we iterate.
  const std::vector<DialogPopupHost*> hosts = activeDialogHosts();
  for (DialogPopupHost* host : hosts) {
    if (host != this && host->isOpen() && host->m_parentSurface == self) {
      host->cancel();
    }
  }
}

void DialogPopupHost::initializeBase(
    DisplayConnection& displayConnection, DialogPopupSettingsProvider settings, RenderContext& renderContext
) {
  m_displayConnection = &displayConnection;
  m_settings = std::move(settings);
  m_renderContext = &renderContext;
  m_popupHosts = nullptr;
}

void DialogPopupHost::initializeBase(
    DisplayConnection& displayConnection, DialogPopupSettingsProvider settings, RenderContext& renderContext,
    LayerPopupHostRegistry& popupHosts
) {
  m_displayConnection = &displayConnection;
  m_settings = std::move(settings);
  m_renderContext = &renderContext;
  m_popupHosts = &popupHosts;
}

void DialogPopupHost::setTextScale(std::optional<float> scale) {
  m_textScale = scale;
  if (m_surface != nullptr) {
    m_surface->renderTarget().setTextScale(m_textScale);
    m_surface->requestLayout();
  }
}

bool DialogPopupHost::openPopup(std::uint32_t width, std::uint32_t height) {
  return openPopupAsChild(PopupSurfaceConfig{.width = width, .height = height}, {});
}

bool DialogPopupHost::openPopupAsChild(PopupSurfaceConfig config, const PopupParentGeometry& parent) {
  if (!ShellPopup::usesX11(m_displayConnection) || m_renderContext == nullptr) {
    return false;
  }

  destroyPopup();
  m_parentSurface = parent.surfaceHandle;

  auto surface = std::make_unique<ShellPopup>(*m_displayConnection);
  surface->setRenderContext(m_renderContext);
  surface->renderTarget().setTextScale(m_textScale);
  surface->setAnimationManager(&m_animations);
  surface->setConfigureCallback([this](std::uint32_t /*w*/, std::uint32_t /*h*/) { requestLayout(); });
  surface->setPrepareFrameCallback([this](bool needsUpdate, bool needsLayout) {
    prepareFrame(needsUpdate, needsLayout);
  });

  m_chrome = popup_chrome::computeGeometry(
      static_cast<float>(config.width), static_cast<float>(config.height), settings().shadow,
      Style::popupShadowsEnabled()
  );
  popup_chrome::applyToConfig(
      config, m_chrome,
      popup_chrome::Attachment{
          .horizontal = popup_chrome::HorizontalAttachment::Center, .vertical = popup_chrome::VerticalAttachment::Center
      }
  );

  m_surface = std::move(surface);
  m_openInProgress = true;
  const bool initialized = m_surface->openX11(
      config, ShellPopup::Placement::Dialog, [this](const PointerEvent& event) { onPointerEvent(event); },
      [this](const KeyboardEvent& event) { onKeyboardEvent(event); }, [this] { cancel(); }
  );
  m_openInProgress = false;
  if (!initialized) {
    destroyPopup();
    return false;
  }
  if (m_closeRequestedDuringOpen) {
    destroyPopup();
    return false;
  }
  if (m_surface == nullptr) {
    return false;
  }
  popup_chrome::setContentInputRegion(*m_surface, m_chrome);
  return true;
}

void DialogPopupHost::destroyPopup() {
  if (m_openInProgress) {
    m_closeRequestedDuringOpen = true;
    return;
  }
  closeChildPopups();
  m_closeRequestedDuringOpen = false;
  if (m_attachedToHost && m_popupHosts != nullptr) {
    m_popupHosts->endAttachedPopup(m_parentSurface);
    m_attachedToHost = false;
  }
  m_pointerInside = false;
  m_parentSurface = nullptr;
  m_inputDispatcher.setSceneRoot(nullptr);
  // onSheetClose hook fires before scene tear-down so subclasses can run
  // any sheet-specific cleanup (e.g. FileDialogView::onClose()) while their
  // sheet pointer is still wired into the scene.
  if (m_sceneRoot != nullptr || m_surface != nullptr) {
    onSheetClose();
  }
  m_bgNode = nullptr;
  m_panelShadow = nullptr;
  m_contentNode = nullptr;
  m_sceneRoot.reset();
  m_surface.reset();
  m_chrome = {};
}

void DialogPopupHost::closeAfterAccept() { destroyPopup(); }

DialogPopupSettings DialogPopupHost::settings() const { return m_settings ? m_settings() : DialogPopupSettings{}; }

float DialogPopupHost::uiScale() const { return std::max(0.1F, settings().uiScale); }

bool DialogPopupHost::onPointerEvent(const PointerEvent& event) {
  if (m_surface == nullptr) {
    return false;
  }

  const bool captured = m_inputDispatcher.pointerCaptured();
  float localX = 0.0F;
  float localY = 0.0F;
  const bool mapped = mapPointerEvent(event, localX, localY);
  if (!mapped) {
    if ((event.type == PointerEvent::Type::Leave && event.surface == m_parentSurface)
        || (event.type == PointerEvent::Type::Motion && event.surface == m_parentSurface && m_pointerInside)) {
      m_pointerInside = false;
      if (!captured) {
        m_inputDispatcher.pointerLeave();
      }
      markDirtyTail();
    }
    return false;
  }

  switch (event.type) {
  case PointerEvent::Type::Enter:
    m_pointerInside = true;
    m_inputDispatcher.pointerEnter(localX, localY, event.serial);
    break;
  case PointerEvent::Type::Leave:
    m_pointerInside = false;
    if (!captured) {
      m_inputDispatcher.pointerLeave();
    }
    break;
  case PointerEvent::Type::Motion:
    if (!captured && !m_pointerInside) {
      m_pointerInside = true;
      m_inputDispatcher.pointerEnter(localX, localY, event.serial);
    } else {
      m_inputDispatcher.pointerMotion(localX, localY, event.serial);
    }
    break;
  case PointerEvent::Type::Button:
    if (!captured && !m_pointerInside) {
      m_pointerInside = true;
      m_inputDispatcher.pointerEnter(localX, localY, event.serial);
    } else {
      m_inputDispatcher.pointerMotion(localX, localY, event.serial);
    }
    m_inputDispatcher.pointerButton(localX, localY, event.button, event.pressed, event.serial, event.time, event.touch);
    break;
  case PointerEvent::Type::Axis:
    if (!captured && !m_pointerInside) {
      m_pointerInside = true;
      m_inputDispatcher.pointerEnter(localX, localY, event.serial);
    } else {
      m_inputDispatcher.pointerMotion(localX, localY, event.serial);
    }
    m_inputDispatcher.pointerAxis(
        localX, localY, event.axis, event.axisSource, event.axisValue, event.axisDiscrete, event.axisValue120,
        event.axisLines
    );
    break;
  }

  markDirtyTail();
  return true;
}

void DialogPopupHost::onKeyboardEvent(const KeyboardEvent& event) {
  if (m_surface == nullptr) {
    return;
  }

  if (event.pressed && !event.preedit && KeybindMatcher::matches(KeybindAction::Cancel, event.sym, event.modifiers)) {
    cancel();
    return;
  }

  if (preDispatchKeyboard(event)) {
    markDirtyTail();
    return;
  }

  m_inputDispatcher.keyEvent(event.sym, event.utf32, event.modifiers, event.pressed, event.preedit);
  markDirtyTail();
}

void DialogPopupHost::requestLayout() {
  if (m_surface != nullptr) {
    m_surface->requestLayout();
  }
}

void DialogPopupHost::requestRedraw() {
  if (m_surface != nullptr) {
    m_surface->requestRedraw();
  }
}

void DialogPopupHost::requestUpdateOnly() {
  if (m_surface != nullptr) {
    m_surface->requestUpdateOnly();
  }
}

SurfaceHandle* DialogPopupHost::surfaceHandle() const noexcept {
  return m_surface != nullptr ? m_surface->surfaceHandle() : nullptr;
}

std::uint32_t DialogPopupHost::width() const noexcept { return m_surface != nullptr ? m_surface->width() : 0; }

std::uint32_t DialogPopupHost::height() const noexcept { return m_surface != nullptr ? m_surface->height() : 0; }

Renderer& DialogPopupHost::renderer() const noexcept { return m_surface->renderTarget().renderer(); }

void DialogPopupHost::cancel() {
  if (m_surface == nullptr) {
    return;
  }
  destroyPopup();
  cancelToFacade();
}

void DialogPopupHost::prepareFrame(bool needsUpdate, bool needsLayout) {
  if (m_surface == nullptr || m_renderContext == nullptr) {
    return;
  }

  const auto width = m_surface->width();
  const auto height = m_surface->height();
  if (width == 0 || height == 0) {
    return;
  }

  m_renderContext->makeCurrent(m_surface->renderTarget());

  const bool needsSceneBuild = m_sceneRoot == nullptr
      || static_cast<std::uint32_t>(std::round(m_sceneRoot->width())) != width
      || static_cast<std::uint32_t>(std::round(m_sceneRoot->height())) != height;
  if (needsSceneBuild) {
    buildScene(width, height);
  }

  if (needsUpdate) {
    UiPhaseScope updatePhase(UiPhase::Update);
    runUpdatePhase();
  }
  if (needsLayout) {
    UiPhaseScope layoutPhase(UiPhase::Layout);
    layoutScene(static_cast<float>(width), static_cast<float>(height));
  }
  if (needsUpdate && m_sceneRoot != nullptr && m_sceneRoot->layoutDirty()) {
    requestLayout();
  }
}

void DialogPopupHost::buildScene(std::uint32_t width, std::uint32_t height) {
  (void)width;
  (void)height;
  m_sceneRoot = ui::node({});
  m_sceneRoot->setAnimationManager(&m_animations);
  if (Style::popupShadowsEnabled()) {
    m_panelShadow = popup_chrome::addShadow(*m_sceneRoot, m_chrome, settings().shadow, Style::scaledRadiusXl());
  }

  auto bg = ui::box({
      .configure = [](Box& box) { box.setDialogStyle(); },
  });
  m_bgNode = static_cast<Box*>(m_sceneRoot->addChild(std::move(bg)));

  auto content = ui::node({});
  m_contentNode = content.get();
  m_sceneRoot->addChild(std::move(content));

  m_inputDispatcher.setSceneRoot(m_sceneRoot.get());
  m_inputDispatcher.setCursorShapeCallback([this](std::uint32_t serial, std::uint32_t shape) {
    m_displayConnection->setCursorShape(serial, shape);
  });
  m_surface->setSceneRoot(m_sceneRoot.get());

  populateContent(
      m_contentNode, static_cast<std::uint32_t>(std::round(m_chrome.contentWidth)),
      static_cast<std::uint32_t>(std::round(m_chrome.contentHeight))
  );

  if (auto* focusArea = initialFocusArea(); focusArea != nullptr) {
    m_inputDispatcher.setFocus(focusArea);
  }

  layoutScene(static_cast<float>(width), static_cast<float>(height));
  syncPointerStateFromCurrentPosition();

  DeferredCall::callLater([this] {
    if (m_surface == nullptr) {
      return;
    }
    if (auto* focusArea = initialFocusArea(); focusArea != nullptr) {
      m_inputDispatcher.setFocus(focusArea);
    }
  });
}

void DialogPopupHost::syncSceneGeometryFromSurface() {
  if (m_sceneRoot == nullptr || m_surface == nullptr) {
    return;
  }
  const std::uint32_t surfaceWidth = m_surface->width();
  const std::uint32_t surfaceHeight = m_surface->height();
  if (surfaceWidth == 0 || surfaceHeight == 0) {
    return;
  }

  const auto surfW = static_cast<float>(surfaceWidth);
  const auto surfH = static_cast<float>(surfaceHeight);
  if (surfaceWidth != m_chrome.surfaceWidth || surfaceHeight != m_chrome.surfaceHeight) {
    const auto& bleed = m_chrome.bleed;
    m_chrome.contentWidth = std::max(1.0F, surfW - static_cast<float>(bleed.left + bleed.right));
    m_chrome.contentHeight = std::max(1.0F, surfH - static_cast<float>(bleed.up + bleed.down));
    m_chrome.surfaceWidth = surfaceWidth;
    m_chrome.surfaceHeight = surfaceHeight;
    popup_chrome::setContentInputRegion(*m_surface, m_chrome);
  }

  m_sceneRoot->setSize(surfW, surfH);
  const float panelX = m_chrome.contentX();
  const float panelY = m_chrome.contentY();
  const float panelW = m_chrome.contentWidth;
  const float panelH = m_chrome.contentHeight;
  if (m_panelShadow != nullptr && Style::popupShadowsEnabled()) {
    const auto shadow = settings().shadow;
    const auto offset = shadowDirectionOffset(shadow.direction);
    m_panelShadow->setPosition(panelX + static_cast<float>(offset.x), panelY + static_cast<float>(offset.y));
    m_panelShadow->setFrameSize(panelW, panelH);
  }
  if (m_bgNode != nullptr) {
    m_bgNode->setPosition(panelX, panelY);
    m_bgNode->setSize(panelW, panelH);
  }
  const float padding = computePadding(uiScale());
  const float contentWidth = panelW - padding * 2.0F;
  const float contentHeight = panelH - padding * 2.0F;
  if (m_contentNode != nullptr) {
    m_contentNode->setPosition(panelX + padding, panelY + padding);
    m_contentNode->setSize(contentWidth, contentHeight);
  }
}

void DialogPopupHost::layoutScene(float width, float height) {
  (void)width;
  (void)height;
  if (m_sceneRoot == nullptr || m_surface == nullptr) {
    return;
  }

  syncSceneGeometryFromSurface();

  const float padding = computePadding(uiScale());
  float contentWidth = m_chrome.contentWidth - padding * 2.0F;
  float contentHeight = m_chrome.contentHeight - padding * 2.0F;

  layoutSheet(contentWidth, contentHeight);

  syncSceneGeometryFromSurface();
}

bool DialogPopupHost::mapPointerEvent(const PointerEvent& event, float& localX, float& localY) const noexcept {
  if (m_surface == nullptr) {
    return false;
  }
  localX = static_cast<float>(event.sx);
  localY = static_cast<float>(event.sy);
  return true;
}

void DialogPopupHost::syncPointerStateFromCurrentPosition() {
  if (m_displayConnection == nullptr || m_surface == nullptr || !m_displayConnection->hasPointerPosition()) {
    return;
  }

  PointerEvent synthetic;
  synthetic.type = PointerEvent::Type::Motion;
  synthetic.surface = m_displayConnection->lastPointerSurface();
  synthetic.sx = m_displayConnection->lastPointerX();
  synthetic.sy = m_displayConnection->lastPointerY();
  synthetic.serial = m_displayConnection->lastInputSerial();

  float localX = 0.0F;
  float localY = 0.0F;
  if (!mapPointerEvent(synthetic, localX, localY)) {
    return;
  }

  m_pointerInside = true;
  m_inputDispatcher.pointerEnter(localX, localY, synthetic.serial);
  markDirtyTail();
}

void DialogPopupHost::markDirtyTail() {
  if (m_sceneRoot == nullptr) {
    return;
  }
  if (!m_sceneRoot->paintDirty() && !m_sceneRoot->layoutDirty()) {
    return;
  }
  if (m_sceneRoot->layoutDirty()) {
    requestLayout();
  } else {
    requestRedraw();
  }
}
