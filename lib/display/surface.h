#pragma once

#include "core/timer_manager.h"
#include "render/core/render_styles.h"
#include "render/render_target.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct OutputHandle;
struct SurfaceHandle;

class AnimationManager;
class Node;
class RenderContext;
class DisplayConnection;

struct InputRect {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;

  bool operator==(const InputRect&) const = default;
};

struct SurfaceShadow {
  float opacity = 0.0F;
  std::vector<InputRect> region;
};

struct SurfaceIdleProfileEntry {
  std::string label;
  std::uint64_t requestUpdate = 0;
  std::uint64_t requestUpdateOnly = 0;
  std::uint64_t requestLayout = 0;
  std::uint64_t requestRedraw = 0;
  std::uint64_t queuedFrameWork = 0;
  std::uint64_t processedFrameWork = 0;
  std::uint64_t queuedRenders = 0;
  std::uint64_t processedQueuedRenders = 0;
  std::uint64_t prepareCallbacks = 0;
  std::uint64_t frameTicks = 0;
  std::uint64_t animationTicks = 0;
  std::uint64_t updateCallbacks = 0;
  std::uint64_t renders = 0;
  double prepareMs = 0.0;
  double frameTickMs = 0.0;
  double animationMs = 0.0;
  double updateMs = 0.0;
  double renderMs = 0.0;
};

struct SurfaceIdleProfileSnapshot {
  SurfaceIdleProfileEntry total;
  std::vector<SurfaceIdleProfileEntry> surfaces;
};

class Surface {
public:
  using ConfigureCallback = std::function<void(std::uint32_t width, std::uint32_t height)>;
  using PrepareFrameCallback = std::function<void(bool needsUpdate, bool needsLayout)>;
  using UpdateCallback = std::function<void()>;
  using FrameTickCallback = std::function<void(float deltaMs)>;
  using ScaleChangedCallback = std::function<void(float scale)>;
  using OutputChangedCallback = std::function<void(OutputHandle* output)>;
  using FirstFrameGate = std::function<bool()>;

  explicit Surface(DisplayConnection& connection) : Surface(&connection) {}
  virtual ~Surface();

  Surface(const Surface&) = delete;
  Surface& operator=(const Surface&) = delete;

  bool isRunning() const noexcept;

  void setConfigureCallback(ConfigureCallback callback);
  void setPrepareFrameCallback(PrepareFrameCallback callback);
  void setUpdateCallback(UpdateCallback callback);
  void setFrameTickCallback(FrameTickCallback callback);
  void setScaleChangedCallback(ScaleChangedCallback callback);
  void setOutputChangedCallback(OutputChangedCallback callback);
  // Holds back the first frame, and so the mapping, until the gate returns true; a held frame stays pending until the
  // next requestRedraw().
  void holdFirstFrameUntil(FirstFrameGate gate);
  virtual void setInputRegion(const std::vector<InputRect>& rects) = 0;
  void setDebugName(std::string name);

  // Approximates a rounded rectangle as a stack of horizontal axis-aligned strips
  // suitable for `region` (which has no curve primitives). The four corner radii
  // are applied independently. `stripPx` is the strip height through the corner
  // bands; smaller is smoother but produces more rects.
  static std::vector<InputRect> tessellateRoundedRect(
      int x, int y, int w, int h, float tlRadius, float trRadius, float brRadius, float blRadius, int stripPx = 1
  );
  static std::vector<InputRect> tessellateRoundedRect(int x, int y, int w, int h, float radius, int stripPx = 1) {
    return tessellateRoundedRect(x, y, w, h, radius, radius, radius, radius, stripPx);
  }
  // Tessellates the same shape the rect shader rasterizes: per-corner Concave/Convex
  // curves around a logical body. (x, y, w, h) describes the BODY rect; the visual
  // rect is the body expanded outward by logicalInset (so callers don't need to
  // pre-compute the bounding box that hosts concave-corner bulges). Concave corners
  // extend outward into the inset margin; convex corners contract the body inward.
  static std::vector<InputRect> tessellateShape(
      int x, int y, int w, int h, const CornerShapes& corners, const RectInsets& logicalInset, const Radii& radii,
      int stripPx = 1
  );
  // Tessellates a rounded rectangle rotated by `rotationRad` around its center
  // (`centerX`, `centerY`) into axis-aligned horizontal strips. When `rotationRad`
  // is zero this reduces to a plain tessellateRoundedRect call.
  static std::vector<InputRect> tessellateRotatedRoundedRect(
      float centerX, float centerY, float width, float height, float radius, float rotationRad, int stripPx = 1
  );
  void requestUpdate();
  void requestUpdateOnly();
  void requestLayout();
  void requestRedraw();
  void requestFrameTick();
  void renderNow();
  /// Discards an in-flight display frame callback without losing queued work
  /// or the tick intent attached to that callback.
  void discardPendingFrameCallback();
  void setAnimationManager(AnimationManager* manager) noexcept { m_animationManager = manager; }
  void setSceneRoot(Node* root);
  void setRenderContext(RenderContext* ctx);
  // Not owned; rendered after the scene root in surface coordinates (see RenderContext::renderScene).
  void setOverlayNode(Node* node);
  RenderContext* renderContext() const noexcept { return m_renderContext; }
  RenderTarget& renderTarget() noexcept { return m_renderTarget; }
  SurfaceHandle* surfaceHandle() const noexcept { return m_surface; }
  const std::string& debugName() const noexcept { return m_debugName; }
  std::uint32_t width() const noexcept { return m_width; }
  std::uint32_t height() const noexcept { return m_height; }
  std::int32_t bufferScale() const noexcept { return m_bufferScale; }
  float effectiveBufferScale() const noexcept;
  std::uint32_t bufferWidthFor(std::uint32_t logicalWidth) const noexcept;
  std::uint32_t bufferHeightFor(std::uint32_t logicalHeight) const noexcept;

  static bool hasPendingFrameWork();
  static void drainPendingFrameWork();
  static bool hasPendingRenders();
  static void drainPendingRenders();
  [[nodiscard]] static SurfaceIdleProfileSnapshot takeIdleProfileSnapshot(bool reset);

protected:
  explicit Surface(DisplayConnection* displayConnection = nullptr);
  void attachX11Window(unsigned long window, DisplayConnection* shadowConnection = nullptr);
  virtual void onConfigure(std::uint32_t width, std::uint32_t height);
  virtual void render();
  virtual void onFrameCallbackDone();
  virtual void onScaleChanged();
  // Debug traces enabled by <envPrefix>_BLUR_TRACE, for role-specific events of derived surfaces.
  void traceEvent(std::string_view event) const;
  void traceRegionEvent(std::string_view event, const std::vector<InputRect>& rects) const;
  // Seed the surface-local configured scale (/120 numerator) from a known output
  // before first sizing, so explicit-output roles measure at the right scale.
  void setConfiguredScaleNumerator(std::uint32_t numerator) noexcept;
  void updateOutputScale(std::int32_t bufferScale, std::uint32_t configuredScaleNumerator);
  void requestFrame();
  void destroySurface();

  // Lets a role opt out of holding its first frame for pending image decodes (the lock screen must map at once).
  void setHoldFirstFrameForPendingContent(bool hold) noexcept { m_holdFirstFrameForPendingContent = hold; }
  void setRunning(bool running) noexcept { m_running = running; }
  void setBufferScale(std::int32_t bufferScale) noexcept { m_bufferScale = bufferScale; }

  SurfaceHandle* m_surface = nullptr;

private:
  struct InvalidationToken {};

  void preparePendingFrame();
  void kickFrameLoop();
  void queueFrameWork(bool runFrameTick = false, float deltaMs = 0.0F);
  void cancelQueuedFrameWork();
  void processQueuedFrameWork();
  void queueRenderIfNeeded();
  void continueAnimationFrameLoop();
  void queueRender();
  void cancelQueuedRender();
  void renderQueuedFrame();
  void onFrameDone();
  bool hasNativeSurface() const noexcept;
  bool frameCallbackPending() const noexcept;
  void createRenderTarget();
  bool ensureRenderTargetReady();
  bool holdFirstFrameForPendingContent();
  void resizeRenderTarget();
  std::uint32_t effectiveScaleNumerator() const noexcept;

  unsigned long m_x11Window = 0;
  DisplayConnection* m_shadowConnection = nullptr;
  Timer m_x11FrameTimer;
  RenderContext* m_renderContext = nullptr;
  RenderTarget m_renderTarget;
  AnimationManager* m_animationManager = nullptr;
  Node* m_sceneRoot = nullptr;
  Node* m_overlayNode = nullptr;
  std::string m_debugName;
  std::shared_ptr<InvalidationToken> m_invalidationToken = std::make_shared<InvalidationToken>();
  ConfigureCallback m_configureCallback;
  PrepareFrameCallback m_prepareFrameCallback;
  UpdateCallback m_updateCallback;
  FrameTickCallback m_frameTickCallback;
  ScaleChangedCallback m_scaleChangedCallback;
  OutputChangedCallback m_outputChangedCallback;
  FirstFrameGate m_firstFrameGate;
  // Pending-content hold for the first frame: bounded by a deadline, re-checked by a short repeating timer.
  std::optional<std::chrono::steady_clock::time_point> m_pendingContentDeadline;
  Timer m_pendingContentTimer;
  bool m_holdFirstFrameForPendingContent = true;
  bool m_firstFrameRendered = false;
  std::optional<std::chrono::steady_clock::time_point> m_lastFrameAt;
  bool m_updateRequested = false;
  bool m_layoutRequested = false;
  bool m_redrawRequested = false;
  bool m_running = false;
  bool m_configured = false;
  bool m_inFrameHandler = false;
  bool m_inPrepareFrame = false;
  bool m_frameWorkQueued = false;
  bool m_frameTickPending = false;
  bool m_frameCallbackShouldTick = false;
  bool m_nextFrameCallbackShouldTick = false;
  bool m_renderQueued = false;
  float m_pendingFrameDeltaMs = 0.0F;
  std::uint32_t m_width = 0;
  std::uint32_t m_height = 0;
  std::int32_t m_bufferScale = 1;
  std::uint32_t m_configuredScaleNumerator = 0;
};

class DisplaySurface : public Surface {
protected:
  explicit DisplaySurface(DisplayConnection& connection) : Surface(&connection), m_connection(connection) {}

  DisplayConnection& m_connection;
};
