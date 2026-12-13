#pragma once

#include "display/popup_surface.h"
#include "display/surface.h"
#include "ui/controls/context_menu_popup.h"

struct PointerEvent;
struct KeyboardEvent;

class ShellPopup final : public DisplaySurface {
public:
  explicit ShellPopup(DisplayConnection& connection) : DisplaySurface(connection) {}
  int configuredX() const noexcept { return m_x; }
  ~ShellPopup() override;

  enum class Placement { Tooltip, Dialog, Menu, Submenu };
  static bool usesX11(DisplayConnection* connection);
  ContextMenuSurfaceFactory menuFactory();
  bool openX11(
      const PopupSurfaceConfig& config, Placement placement, std::function<void(const PointerEvent&)> pointer = {},
      std::function<void(const KeyboardEvent&)> keyboard = {}, std::function<void()> dismiss = {},
      const ShellPopup* parent = nullptr
  );
  void setInputRegion(const std::vector<InputRect>& rects) override;
  bool resize(std::uint32_t width, std::uint32_t height, bool commit = true);
  void repositionAnchor();

private:
  unsigned long m_window = 0;
  int m_x = 0;
  int m_y = 0;
};
