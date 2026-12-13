#pragma once

#include "render/animation/animation_manager.h"
#include "render/scene/input_dispatcher.h"
#include "shell/dialogs/layer_popup_host.h"
#include "shell/display/shell_popup.h"
#include "ui/popup_chrome.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

class Box;
class InputArea;
class Node;
class RectNode;
class Renderer;
class RenderContext;
class DisplayConnection;
struct PopupParentGeometry;
struct KeyboardEvent;
struct PointerEvent;
struct SurfaceHandle;

// Appearance inputs read on demand, so live config changes apply to the next layout.
struct DialogPopupSettings {
  ShadowStyle shadow;
  float uiScale = 1.0F;
};
using DialogPopupSettingsProvider = std::function<DialogPopupSettings()>;

class DialogPopupHost {
public:
  virtual ~DialogPopupHost();

  DialogPopupHost(const DialogPopupHost&) = delete;
  DialogPopupHost& operator=(const DialogPopupHost&) = delete;

  // Pointer/keyboard event dispatch for the popup. Returns true (pointer)
  // when the event was consumed. Subclass presenter overrides should
  // forward verbatim to these.
  bool onPointerEvent(const PointerEvent& event);
  void onKeyboardEvent(const KeyboardEvent& event);

  // Surface invalidation helpers. Forward to the underlying PopupSurface.
  void requestLayout();
  void requestRedraw();
  void requestUpdateOnly();

  bool isOpen() const noexcept { return m_surface != nullptr; }
  bool isInitializing() const noexcept { return m_openInProgress; }
  SurfaceHandle* surfaceHandle() const noexcept;
  std::uint32_t width() const noexcept;
  std::uint32_t height() const noexcept;

  // Text size multiplier for this popup's surface, applied to an open popup too; nullopt follows the RenderContext.
  void setTextScale(std::optional<float> scale);

protected:
  DialogPopupHost();

  // Called once during subclass `initialize` to capture the shared deps.
  void initializeBase(
      DisplayConnection& displayConnection, DialogPopupSettingsProvider settings, RenderContext& renderContext
  );
  void initializeBase(
      DisplayConnection& displayConnection, DialogPopupSettingsProvider settings, RenderContext& renderContext,
      LayerPopupHostRegistry& popupHosts
  );

  [[nodiscard]] bool openPopup(std::uint32_t width, std::uint32_t height);

  // Build the PopupSurface as a child of an xdg parent. Uses the same scene/
  // input/prepareFrame plumbing as openPopup() but bypasses LayerPopupHostRegistry
  // parent resolution.
  [[nodiscard]] bool openPopupAsChild(PopupSurfaceConfig config, const PopupParentGeometry& parent);

  // Tear the popup down — endAttachedPopup, invoke `onSheetClose()` hook,
  // reset the scene tree, drop the PopupSurface. Safe to call repeatedly.
  void destroyPopup();

  // Subclass `accept(T)` calls this before invoking its facade's
  // `complete(T)`. Wraps `destroyPopup()` so the sheet teardown happens
  // before the facade is notified.
  void closeAfterAccept();

  // Tear the popup down and notify the facade via `cancelToFacade()`.
  // Subclasses route their sheet's Cancel button through this. Also fires
  // automatically on Escape and on compositor-initiated dismissal.
  void cancel();

  // Effective UI scale (clamped to a safe minimum). Reads
  // DialogPopupSettings::uiScale.
  float uiScale() const;

  InputDispatcher& inputDispatcher() noexcept { return m_inputDispatcher; }
  const InputDispatcher& inputDispatcher() const noexcept { return m_inputDispatcher; }
  AnimationManager& animations() noexcept { return m_animations; }
  DisplayConnection* displayConnection() const noexcept { return m_displayConnection; }
  DialogPopupSettings settings() const;
  RenderContext* renderContext() const noexcept { return m_renderContext; }
  // Text scale this popup's surface uses; pass to fixed-scale ScaledRenderers measuring for it.
  std::optional<float> textScale() const noexcept { return m_textScale; }
  // Stable Renderer view for this popup's own surface. Valid only while open.
  Renderer& renderer() const noexcept;

  /// Snap `m_sceneRoot` / `m_contentNode` to `m_surface` dimensions. `layoutScene` calls this before and after
  /// `layoutSheet`; subclasses that resize inside `layoutSheet` must call it once after `resize()` before
  /// laying out sheet nodes so measurements use the updated inner size.
  void syncSceneGeometryFromSurface();

  // ── Hooks ────────────────────────────────────────────────────────
  //
  // Pure virtual:
  //   populateContent  : add the sheet to `contentParent`. Wire the sheet's
  //                      onCancel/onApply callbacks here. For the FileDialog
  //                      pattern (sheet constructed earlier in openXxx),
  //                      this is where create()/onOpen()/releaseRoot()
  //                      happen.
  //   layoutSheet      : run the sheet's layout pass at the given content
  //                      width/height (already after padding). Glyph/Color:
  //                      `m_sheet->setSize(w,h); m_sheet->layout(*ctx);`.
  //                      File: `m_dialog->layout(*ctx, w, h);`.
  //   cancelToFacade   : invoke `XxxDialog::cancelIfPending()` (or the
  //                      facade-specific equivalent).
  //   initialFocusArea : InputArea to focus after buildScene; nullptr if
  //                      the sheet does not request initial focus.
  //
  // Optional (defaulted):
  //   computePadding   : padding around the content node, in logical px.
  //                      Default is `uiScale * 12.0F`. FileDialog overrides
  //                      to derive from `m_dialog->hasDecoration()` and
  //                      `m_dialog->contentScale()`.
  //   runUpdatePhase   : hook for the prepareFrame Update phase. Default
  //                      no-op. FileDialog overrides to run
  //                      `m_dialog->update(*ctx)` inside a UiPhaseScope
  //                      (the base wraps the call in the phase scope).
  //   preDispatchKeyboard : called before InputDispatcher dispatch.
  //                      Returns true to short-circuit. FileDialog
  //                      overrides to forward to
  //                      `m_dialog->handleGlobalKey(...)`.
  //   onSheetClose     : called inside `destroyPopup()` after the parent
  //                      attach has been ended and before the scene tree is
  //                      reset. Default no-op. FileDialog overrides to
  //                      `m_dialog->onClose()` and reset its `unique_ptr`.
  virtual void populateContent(Node* contentParent, std::uint32_t width, std::uint32_t height) = 0;
  virtual void layoutSheet(float contentWidth, float contentHeight) = 0;
  virtual void cancelToFacade() = 0;
  virtual InputArea* initialFocusArea() = 0;

  virtual float computePadding(float scale) const { return scale * 12.0F; }
  virtual void runUpdatePhase() {}
  virtual bool preDispatchKeyboard(const KeyboardEvent& /*event*/) { return false; }
  virtual void onSheetClose() {}

  // Owned shared state. Subclasses don't manipulate these directly outside
  // of the `populateContent` / `layoutSheet` hooks where appropriate.
  DisplayConnection* m_displayConnection = nullptr;
  DialogPopupSettingsProvider m_settings;
  RenderContext* m_renderContext = nullptr;
  LayerPopupHostRegistry* m_popupHosts = nullptr;
  std::optional<float> m_textScale;

  std::unique_ptr<ShellPopup> m_surface;
  popup_chrome::Geometry m_chrome;
  AnimationManager m_animations;
  std::unique_ptr<Node> m_sceneRoot;
  Box* m_bgNode = nullptr;
  RectNode* m_panelShadow = nullptr;
  Node* m_contentNode = nullptr;
  InputDispatcher m_inputDispatcher;
  bool m_attachedToHost = false;
  SurfaceHandle* m_parentSurface = nullptr;
  bool m_pointerInside = false;
  bool m_openInProgress = false;
  bool m_closeRequestedDuringOpen = false;

private:
  // Tear down any popup parented to this one (e.g. a glyph/color/file picker
  // opened from inside this popup) before this surface is destroyed. xdg-shell
  // requires popups be destroyed topmost-first. Resolved via the active-host
  // registry because the child may be an app-owned singleton this popup has no
  // direct handle to.
  void closeChildPopups();

  void prepareFrame(bool needsUpdate, bool needsLayout);
  void buildScene(std::uint32_t width, std::uint32_t height);
  void layoutScene(float width, float height);
  bool mapPointerEvent(const PointerEvent& event, float& localX, float& localY) const noexcept;
  void syncPointerStateFromCurrentPosition();
  void markDirtyTail();
};
