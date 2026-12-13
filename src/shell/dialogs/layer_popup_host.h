#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

class DisplayConnection;
struct OutputHandle;
struct SurfaceHandle;

struct LayerPopupParentContext {
  SurfaceHandle* surface = nullptr;
  OutputHandle* output = nullptr;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  bool usedFallback = false;

  std::pair<std::int32_t, std::int32_t> centeringOffset(DisplayConnection& displayConnection) const;
};

class LayerPopupHostRegistry {
public:
  using ContextResolver = std::function<std::optional<LayerPopupParentContext>(SurfaceHandle*)>;
  using PopupHook = std::function<void(SurfaceHandle*)>;
  using FallbackResolver = std::function<std::optional<LayerPopupParentContext>()>;

  void registerHost(
      ContextResolver contextResolver, PopupHook beginAttachedPopup = {}, PopupHook endAttachedPopup = {},
      FallbackResolver fallbackResolver = {}
  );

  std::optional<LayerPopupParentContext> contextForSurface(SurfaceHandle* surface) const;
  std::optional<LayerPopupParentContext> fallbackContext() const;
  std::optional<LayerPopupParentContext> resolveForInput(DisplayConnection& displayConnection) const;

  void beginAttachedPopup(SurfaceHandle* surface) const;
  void endAttachedPopup(SurfaceHandle* surface) const;

private:
  struct Host {
    ContextResolver contextResolver;
    PopupHook beginAttachedPopup;
    PopupHook endAttachedPopup;
    FallbackResolver fallbackResolver;
  };

  std::vector<Host> m_hosts;
};
