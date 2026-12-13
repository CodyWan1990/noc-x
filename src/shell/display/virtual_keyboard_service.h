#pragma once

#include <cstdint>
#include <functional>
#include <utility>

enum class VirtualPasteShortcut : std::uint8_t {
  CtrlV = 0,
  CtrlShiftV = 1,
  ShiftInsert = 2,
};

class VirtualKeyboardService {
public:
  void setNativePaste(std::function<bool(VirtualPasteShortcut)> paste) { m_nativePaste = std::move(paste); }
  bool isAvailable() const noexcept { return static_cast<bool>(m_nativePaste); }
  [[nodiscard]] bool sendPasteShortcut(VirtualPasteShortcut shortcut) const {
    return m_nativePaste && m_nativePaste(shortcut);
  }

private:
  std::function<bool(VirtualPasteShortcut)> m_nativePaste;
};
